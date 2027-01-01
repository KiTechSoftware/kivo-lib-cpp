#include "internal.h"
typedef struct { Str *uris;size_t n,cap;Ctx *c; } Ns;
static int scmp(const void *a,const void *b){return cmp(*(const Str*)a,*(const Str*)b);}
static int ncmp(const void *a,const void *b){const Entry *x=(const Entry*)a,*y=(const Entry*)b;
 int n=cmp(x->name.uri,y->name.uri);return n?n:cmp(x->name.local,y->name.local);}
static Entry *sorted(Ctx *c,Entry *e,size_t n){Entry *a;if(!n)return NULL;a=(Entry*)alloca_k(c,n*sizeof(*a));memcpy(a,e,n*sizeof(*a));qsort(a,n,sizeof(*a),ncmp);return a;}
static void ns_add(Ns *s,Str u){size_t i;if(!u.n)return;for(i=0;i<s->n;i++)if(same(s->uris[i],u))return;
 if(s->n==s->cap){size_t cap=s->cap?s->cap*2:8;Str *p=(Str*)alloca_k(s->c,cap*sizeof(*p));if(s->n)memcpy(p,s->uris,s->n*sizeof(*p));s->uris=p;s->cap=cap;}s->uris[s->n++]=u;}
static void walk(Ns *s,Val *v){size_t i;for(i=0;i<v->na;i++){ns_add(s,v->attrs[i].name.uri);walk(s,v->attrs[i].v);}
 for(i=0;i<v->np;i++){ns_add(s,v->props[i].name.uri);walk(s,v->props[i].v);}
 for(i=0;i<v->ni;i++){if(v->items[i].named)ns_add(s,v->items[i].name.uri);walk(s,v->items[i].v);}}
static Ns namespaces(Ctx *c,Val *v){Ns s={0};s.c=c;walk(&s,v);if(s.n)qsort(s.uris,s.n,sizeof(Str),scmp);return s;}
static size_t prefix(Ns *s,Str uri){size_t i;for(i=0;i<s->n;i++)if(same(uri,s->uris[i]))return i+1;return 0;}
static void prefix_out(Buf *b,size_t n){char tmp[40];sprintf(tmp,"ns%lu",(unsigned long)n);puts_k(b,tmp);}
static void json_name(Buf *b,Ns *s,Name n){puts_k(b,"{\"local\":");quote_k(b,n.local,1);
 if(n.uri.n){Buf p={b->c,0,0,0};prefix_out(&p,prefix(s,n.uri));puts_k(b,",\"namespace\":");quote_k(b,slice(p.p,p.n),1);}puts_k(b,"}");}
static void json_val(Buf *b,Ns *s,Val *v);
static void json_entry(Buf *b,Ns *s,Name n,Val *v){puts_k(b,"{\"@name\":");json_name(b,s,n);puts_k(b,",\"@value\":");json_val(b,s,v);puts_k(b,"}");}
static void json_val(Buf *b,Ns *s,Val *v){
 size_t i;Entry *e;puts_k(b,"{\"@type\":");quote_k(b,str(v->kind),1);
 if(!strcmp(v->kind,"object")){
  puts_k(b,",\"@value\":[");e=sorted(b->c,v->props,v->np);
  for(i=0;i<v->np;i++){if(i)puts_k(b,",");json_entry(b,s,e[i].name,e[i].v);}puts_k(b,"]");
 }else if(!strcmp(v->kind,"array")){
  puts_k(b,",\"@value\":[");for(i=0;i<v->ni;i++){if(i)puts_k(b,",");if(v->items[i].named)json_entry(b,s,v->items[i].name,v->items[i].v);else json_val(b,s,v->items[i].v);}puts_k(b,"]");
 }else if(strcmp(v->kind,"null")){
  puts_k(b,",\"@value\":");if(!strcmp(v->kind,"string")||!strcmp(v->kind,"number"))quote_k(b,v->text,1);else puts_s(b,v->text);
 }
 if(v->na){puts_k(b,",\"@attributes\":[");e=sorted(b->c,v->attrs,v->na);
  for(i=0;i<v->na;i++){if(i)puts_k(b,",");json_entry(b,s,e[i].name,e[i].v);}puts_k(b,"]");}
 puts_k(b,"}");
}
void envelope_k(Ctx *c,Buf *b,Val *v){Ns s=namespaces(c,v);size_t i;
 puts_k(b,"{\"@namespaces\":{");for(i=0;i<s.n;i++){if(i)puts_k(b,",");puts_k(b,"\"");prefix_out(b,i+1);puts_k(b,"\":");quote_k(b,s.uris[i],1);}
 puts_k(b,"},\"@value\":");json_val(b,&s,v);puts_k(b,"}");}
static void name_out(Buf *b,Ns *s,Name n){if(n.uri.n){prefix_out(b,prefix(s,n.uri));puts_k(b,":");}
 if(valid_name(n.local))puts_s(b,n.local);else quote_k(b,n.local,0);}
static void value_out(Buf *,Ns *,Val *,int,int);
static void attr_out(Buf *b,Ns *s,Val *v,int d){
 size_t i;Entry *e=sorted(b->c,v->attrs,v->na);if(!v->na)return;puts_k(b,"(\n");
 for(i=0;i<v->na;i++){if(i)puts_k(b,",\n");indent_k(b,d+1);puts_k(b,"@");name_out(b,s,e[i].name);
  if(e[i].v->na){puts_k(b," ");attr_out(b,s,e[i].v,d+1);}puts_k(b," = ");value_out(b,s,e[i].v,d+1,1);}
 puts_k(b,"\n");indent_k(b,d);puts_k(b,")");
}
static void named_out(Buf *b,Ns *s,Name n,Val *v,int d,int top){
 name_out(b,s,n);if(v->na){puts_k(b," ");attr_out(b,s,v,d);}
 if(!strcmp(v->kind,"object")&&!(top&&!n.uri.n&&eq(n.local,"schema")))puts_k(b," ");
 else puts_k(b," = ");value_out(b,s,v,d,1);
}
static void value_out(Buf *b,Ns *s,Val *v,int d,int omit){
 size_t i;Entry *e;if((size_t)d>b->c->nesting)fail_k(b->c,"RESOURCE","format","output nesting exceeded",0,0);
 if(!omit&&v->na){attr_out(b,s,v,d);puts_k(b," ");}
 if(!strcmp(v->kind,"object")){
  if(!v->np){puts_k(b,"{}");return;}puts_k(b,"{\n");e=sorted(b->c,v->props,v->np);
  for(i=0;i<v->np;i++){if(i)puts_k(b,",\n");indent_k(b,d+1);named_out(b,s,e[i].name,e[i].v,d+1,0);}
  puts_k(b,"\n");indent_k(b,d);puts_k(b,"}");
 }else if(!strcmp(v->kind,"array")){
  if(!v->ni){puts_k(b,"[]");return;}puts_k(b,"[\n");
  for(i=0;i<v->ni;i++){if(i)puts_k(b,",\n");indent_k(b,d+1);
   if(v->items[i].named)named_out(b,s,v->items[i].name,v->items[i].v,d+1,0);else value_out(b,s,v->items[i].v,d+1,0);}
  puts_k(b,"\n");indent_k(b,d);puts_k(b,"]");
 }else if(!strcmp(v->kind,"string"))quote_k(b,v->text,0);
 else if(!strcmp(v->kind,"null"))puts_k(b,"null");else puts_s(b,v->text);
}
void canonical_k(Ctx *c,Buf *b,Val *v){
 Ns s=namespaces(c,v);size_t i;for(i=0;i<s.n;i++){puts_k(b,"namespace ");prefix_out(b,i+1);puts_k(b," = ");quote_k(b,s.uris[i],0);puts_k(b,"\n");}
 if(!strcmp(v->kind,"object")&&!v->na&&v->np){Entry *e=sorted(c,v->props,v->np);
  for(i=0;i<v->np;i++){named_out(b,&s,e[i].name,e[i].v,0,1);puts_k(b,"\n");}}
 else {value_out(b,&s,v,0,0);puts_k(b,"\n");}
}
