#include "internal.h"
#include "kivo.h"
static void defaults(Ctx *c){
 c->source_limit=1048576;c->nesting=128;c->tokens=100000;c->visits=100000;
 c->expansion=8388608;c->digits=4096;c->exponent=10000;c->comments=64;c->work=1000000;
 c->aggregate_bytes=8388608;c->aggregate_tokens=800000;c->import_docs=256;
 c->import_depth=32;c->pattern_length=4096;c->pattern_repeat=1000;c->applications=100000;
}
static void limit(Ctx *c,yyjson_val *o,const char *key,size_t *dest,size_t max){
 yyjson_val *v=yyjson_obj_get(o,key);if(!v)return;
 if(!yyjson_is_uint(v)||!yyjson_get_uint(v)||yyjson_get_uint(v)>max)
  fail_k(c,"RESOURCE","resolve","invalid resource limit",0,0);
 *dest=(size_t)yyjson_get_uint(v);
}
static void limits(Ctx *c,yyjson_val *req){
 yyjson_val *o=yyjson_obj_get(req,"limits");
 limit(c,o,"sourceBytes",&c->source_limit,16777216);limit(c,o,"nesting",&c->nesting,128);
 limit(c,o,"tokens",&c->tokens,1000000);limit(c,o,"visits",&c->visits,1000000);
 limit(c,o,"expansionBytes",&c->expansion,67108864);limit(c,o,"numericDigits",&c->digits,4096);
 limit(c,o,"decimalExponent",&c->exponent,10000);limit(c,o,"commentDepth",&c->comments,256);
 limit(c,o,"patternWork",&c->work,100000000);
 limit(c,o,"aggregateBytes",&c->aggregate_bytes,134217728);
 limit(c,o,"aggregateTokens",&c->aggregate_tokens,8000000);
 limit(c,o,"importedDocuments",&c->import_docs,1024);
 limit(c,o,"importDepth",&c->import_depth,64);
 limit(c,o,"patternLength",&c->pattern_length,16384);
 limit(c,o,"patternRepetition",&c->pattern_repeat,1000);
 limit(c,o,"schemaApplications",&c->applications,1000000);
}
static char *result_copy(Buf *b){char *p=(char*)malloc(b->n+1);if(p){if(b->n)memcpy(p,b->p,b->n);p[b->n]=0;}return p;}
static int issue_cmp(const void *a,const void *b){
 const Violation *x=*(const Violation*const*)a,*y=*(const Violation*const*)b;int d=strcmp(x->path,y->path);
 return d?d:strcmp(x->key,y->key);
}
static char *diagnostic(Ctx *c){
 if(c->nissues&&!strcmp(c->code,"VALIDATION")){
  size_t i,n=32;Violation *v;Violation **a=(Violation**)malloc(c->nissues*sizeof(*a));char *out,*p;
  if(!a)return NULL;for(v=c->issues,i=0;v;v=v->next){a[i++]=v;n+=strlen(v->path)+strlen(v->key)+180;}
  qsort(a,c->nissues,sizeof(*a),issue_cmp);out=(char*)malloc(n);if(!out){free(a);return NULL;}
  p=out;p+=sprintf(p,"{\"diagnostics\":[");
  for(i=0;i<c->nissues;i++)p+=sprintf(p,"%s{\"code\":\"KIVO_VALIDATION\",\"phase\":\"validate\",\"path\":[%s],\"message\":\"constraint failed\",\"constraint\":\"%s\"}",i?",":"",a[i]->path,a[i]->key);
  sprintf(p,"]}");free(a);return out;
 }
 /* Messages and codes are internal constants. Path is generated as JSON. */
 const char *path=c->path?c->path:"",*constraint=c->constraint?c->constraint:"";
 const char *code=c->code?c->code:"RESOURCE",*phase=c->phase?c->phase:"resolve",*msg=c->message?c->message:"operation failed";
 size_t n=strlen(path)+strlen(constraint)+strlen(code)+strlen(phase)+strlen(msg)+256;
 char *p=(char*)malloc(n);if(!p)return NULL;
 if(!strcmp(code,"SYNTAX"))sprintf(p,"{\"diagnostics\":[{\"code\":\"KIVO_%s\",\"phase\":\"%s\",\"path\":[%s],\"message\":\"%s\",\"source\":\"<input>\",\"span\":{\"start\":%lu,\"end\":%lu}}]}",code,phase,path,msg,(unsigned long)c->start,(unsigned long)c->end);
 else if(*constraint)sprintf(p,"{\"diagnostics\":[{\"code\":\"KIVO_%s\",\"phase\":\"%s\",\"path\":[%s],\"message\":\"%s\",\"constraint\":\"%s\"}]}",code,phase,path,msg,constraint);
 else sprintf(p,"{\"diagnostics\":[{\"code\":\"KIVO_%s\",\"phase\":\"%s\",\"path\":[%s],\"message\":\"%s\"}]}",code,phase,path,msg);
 return p;
}
static char *run(Str input,const char *operation,const char *mode,yyjson_val *req){
 Ctx *c=(Ctx*)calloc(1,sizeof(Ctx));char *out;Tokens ts;Stmt *st;Val *v;Buf b;
 if(!c)return NULL;defaults(c);try {
 limits(c,req);
 {yyjson_val *version=yyjson_obj_get(req,"specVersion");
  if(version&&(!yyjson_is_str(version)||strcmp(yyjson_get_str(version),"1.0")))fail_k(c,"VERSION","resolve","unsupported specification version",0,0);}
 ts=lex_k(c,input);st=parse_k(c,ts);v=resolve_k(c,st,req);
 {Buf canon={c,0,0,0};canonical_k(c,&canon,v);
  if(canon.n>c->expansion-c->expanded)fail_k(c,"RESOURCE","resolve","expansion budget exceeded",0,0);}
 if(!strcmp(operation,"schema"))schemas_k(c,v,req,1);
 if(!strcmp(operation,"validate"))schemas_k(c,v,req,0);
 /* The wire envelope has overhead beyond the canonical value budget. */
 c->expansion=134217728;
 b.c=c;b.p=NULL;b.n=b.cap=0;
 puts_k(&b,"{\"native\":");envelope_k(c,&b,v);
 if(!strcmp(operation,"canonical")||!strcmp(operation,"format")){
  Buf text={c,0,0,0};
  if(!strcmp(operation,"canonical"))canonical_k(c,&text,v);else format_k(c,&text,ts,mode);
  puts_k(&b,",\"text\":");quote_k(&b,slice(text.p,text.n),1);
 }
 puts_k(&b,"}");out=result_copy(&b);clear_k(c);free(c);return out;
 } catch(const KivoFailure&) {out=diagnostic(c);clear_k(c);free(c);return out;}
 catch(...) {clear_k(c);free(c);return nullptr;}
}
char *kivo_execute(const char *request,size_t length){
 yyjson_doc *doc;yyjson_val *root,*s,*op,*mode;const char *operation,*m;char *result;
 if(!request||length>32u*1024u*1024u)return NULL;
 doc=yyjson_read(request,length,0);if(!doc){const char *e="{\"error\":\"Invalid request JSON\"}";result=(char*)malloc(strlen(e)+1);if(result)strcpy(result,e);return result;}
 root=yyjson_doc_get_root(doc);s=yyjson_obj_get(root,"source");op=yyjson_obj_get(root,"operation");mode=yyjson_obj_get(root,"mode");
 if(!yyjson_is_str(s)||!yyjson_is_str(op)){const char *e="{\"error\":\"Invalid request\"}";result=(char*)malloc(strlen(e)+1);if(result)strcpy(result,e);}
 else{
  operation=yyjson_get_str(op);m=yyjson_is_str(mode)?yyjson_get_str(mode):"standard";
  if(!*m)m="standard";
  if(strcmp(operation,"read")&&strcmp(operation,"canonical")&&strcmp(operation,"format")&&strcmp(operation,"validate")&&strcmp(operation,"schema")){
   const char *e="{\"error\":\"Unknown operation\"}";result=(char*)malloc(strlen(e)+1);if(result)strcpy(result,e);
  }else result=run(slice(yyjson_get_str(s),yyjson_get_len(s)),operation,m,root);
 }
 yyjson_doc_free(doc);return result;
}
void kivo_free(char *p){free(p);}
char *kivo_read(const char *s,size_t n){if(!s&&n)return NULL;return run(slice(s?s:"",n),"read","standard",NULL);}
char *kivo_canonical(const char *s,size_t n){if(!s&&n)return NULL;return run(slice(s?s:"",n),"canonical","standard",NULL);}
char *kivo_format(const char *s,size_t n,const char *mode){if(!s&&n)return NULL;return run(slice(s?s:"",n),"format",mode?mode:"standard",NULL);}

struct kivo_document { Ctx context; Val *root; };
kivo_document *kivo_document_read(const char *source,size_t length,char **diagnostics){
 kivo_document *doc;Ctx *c;Tokens ts;Stmt *st;Buf canonical;
 if(diagnostics)*diagnostics=NULL;
 if(!source&&length)return NULL;
 doc=(kivo_document*)calloc(1,sizeof(*doc));if(!doc)return NULL;
 c=&doc->context;defaults(c);
 try {
 if(length>c->source_limit)fail_k(c,"RESOURCE","lex","source limit exceeded",0,0);
 ts=lex_k(c,copy_k(c,source?source:"",length));st=parse_k(c,ts);doc->root=resolve_k(c,st,NULL);
 canonical.c=c;canonical.p=NULL;canonical.n=canonical.cap=0;canonical_k(c,&canonical,doc->root);
 if(canonical.n>c->expansion-c->expanded)fail_k(c,"RESOURCE","resolve","expansion budget exceeded",0,0);
 return doc;
 } catch(const KivoFailure&) {if(diagnostics)*diagnostics=diagnostic(c);clear_k(c);free(doc);return NULL;}
 catch(...) {clear_k(c);free(doc);return NULL;}
}
void kivo_document_free(kivo_document *doc){if(doc){clear_k(&doc->context);free(doc);}}
const kivo_value *kivo_document_root(const kivo_document *doc){return doc?(const kivo_value*)doc->root:NULL;}
static const Val *value_k(const kivo_value *v){return (const Val*)v;}
static kivo_slice slice_out(Str s){kivo_slice x={s.p,s.n};return x;}
static void name_out_k(kivo_name *out,Name n){if(out){out->namespace_uri=slice_out(n.uri);out->local=slice_out(n.local);}}
kivo_type kivo_value_type(const kivo_value *v){
 const Val *x=value_k(v);if(!x)return KIVO_NULL;
 if(!strcmp(x->kind,"boolean"))return KIVO_BOOLEAN;
 if(!strcmp(x->kind,"number"))return KIVO_NUMBER;
 if(!strcmp(x->kind,"string"))return KIVO_STRING;
 if(!strcmp(x->kind,"object"))return KIVO_OBJECT;
 if(!strcmp(x->kind,"array"))return KIVO_ARRAY;return KIVO_NULL;
}
kivo_slice kivo_value_text(const kivo_value *v){const Val *x=value_k(v);return slice_out(x?x->text:Str{});}
size_t kivo_property_count(const kivo_value *v){const Val *x=value_k(v);return x?x->np:0;}
const kivo_value *kivo_property_at(const kivo_value *v,size_t i,kivo_name *name){
 const Val *x=value_k(v);if(!x||i>=x->np)return NULL;name_out_k(name,x->props[i].name);return (const kivo_value*)x->props[i].v;}
size_t kivo_attribute_count(const kivo_value *v){const Val *x=value_k(v);return x?x->na:0;}
const kivo_value *kivo_attribute_at(const kivo_value *v,size_t i,kivo_name *name){
 const Val *x=value_k(v);if(!x||i>=x->na)return NULL;name_out_k(name,x->attrs[i].name);return (const kivo_value*)x->attrs[i].v;}
size_t kivo_array_count(const kivo_value *v){const Val *x=value_k(v);return x?x->ni:0;}
const kivo_value *kivo_array_at(const kivo_value *v,size_t i,int *named,kivo_name *name){
 const Val *x=value_k(v);if(named)*named=0;if(name)memset(name,0,sizeof(*name));
 if(!x||i>=x->ni)return NULL;if(named)*named=x->items[i].named;
 if(x->items[i].named)name_out_k(name,x->items[i].name);return (const kivo_value*)x->items[i].v;
}
