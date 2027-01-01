#include "internal.h"
typedef struct {const char *path,*key;} Issue;
static Str js(yyjson_val *v){return yyjson_is_str(v)?slice(yyjson_get_str(v),yyjson_get_len(v)):str("");}
static int iskind(Val *v,const char *k){return !strcmp(v->kind,k);}
static void schema_bad(Ctx *c){fail_k(c,"SCHEMA","schema","invalid JSON schema",0,0);}
static int type_ok(Str t,Val *v){
 if(eq(t,"integer"))return iskind(v,"number")&&integer_k(v->text);
 return eq(t,v->kind);
}
static int valid_type(Str t){return eq(t,"object")||eq(t,"array")||eq(t,"string")||eq(t,"number")||eq(t,"integer")||eq(t,"boolean")||eq(t,"null");}
static Val *prop(Val *v,Str key){size_t i;for(i=0;i<v->np;i++)if(!v->props[i].name.uri.n&&same(v->props[i].name.local,key))return v->props[i].v;return NULL;}
static void represent(Ctx *c,Val *v,size_t depth){
 size_t i;if(depth>c->nesting)fail_k(c,"RESOURCE","validate","nesting exceeded",0,0);
 if(v->na)fail_k(c,"REPRESENTATION","validate","attributes cannot map to JSON",0,0);
 for(i=0;i<v->np;i++){if(v->props[i].name.uri.n)fail_k(c,"REPRESENTATION","validate","namespaces cannot map to JSON",0,0);represent(c,v->props[i].v,depth+1);}
 for(i=0;i<v->ni;i++){if(v->items[i].named)fail_k(c,"REPRESENTATION","validate","named elements cannot map to JSON",0,0);represent(c,v->items[i].v,depth+1);}
}
static const char *path_add(Ctx *c,const char *path,Str key,int index,size_t ix){
 Buf b={c,0,0,0};char num[40];puts_k(&b,path);if(b.n)puts_k(&b,",");
 if(index){sprintf(num,"%lu",(unsigned long)ix);puts_k(&b,"{\"kind\":\"index\",\"index\":");puts_k(&b,num);puts_k(&b,"}");}
 else{puts_k(&b,"{\"kind\":\"property\",\"name\":{\"local\":");quote_k(&b,key,1);puts_k(&b,"}}");}return b.p;
}
static void check(Ctx *c,yyjson_val *s,size_t depth){
 yyjson_val *v,*sub;size_t i,n;const char *key;static const char *maps[]={"$defs","properties","patternProperties","dependentSchemas",NULL};
 static const char *single[]={"items","contains","additionalProperties","unevaluatedProperties","unevaluatedItems","propertyNames","not","if","then","else","contentSchema",NULL};
 static const char *arrays[]={"allOf","anyOf","oneOf","prefixItems",NULL};
 if(depth>c->nesting)fail_k(c,"RESOURCE","schema","schema nesting exceeded",0,0);
 if(yyjson_is_bool(s))return;if(!yyjson_is_obj(s))schema_bad(c);
 v=yyjson_obj_get(s,"type");if(v){if(yyjson_is_str(v)){if(!valid_type(js(v)))schema_bad(c);}
  else if(yyjson_is_arr(v)&&yyjson_arr_size(v)){yyjson_arr_foreach(v,i,n,sub)if(!valid_type(js(sub)))schema_bad(c);}
  else schema_bad(c);}
 v=yyjson_obj_get(s,"required");if(v){if(!yyjson_is_arr(v))schema_bad(c);yyjson_arr_foreach(v,i,n,sub)if(!yyjson_is_str(sub))schema_bad(c);}
 for(i=0;maps[i];i++){v=yyjson_obj_get(s,maps[i]);if(v){size_t it=0;if(!yyjson_is_obj(v))schema_bad(c);
  yyjson_obj_iter iter=yyjson_obj_iter_with(v);yyjson_val *k;while((k=yyjson_obj_iter_next(&iter))){sub=yyjson_obj_iter_get_val(k);check(c,sub,depth+1);it++;}(void)it;}}
 for(i=0;single[i];i++)if((v=yyjson_obj_get(s,single[i])))check(c,v,depth+1);
 for(i=0;arrays[i];i++)if((v=yyjson_obj_get(s,arrays[i]))){size_t j,m;if(!yyjson_is_arr(v)||!yyjson_arr_size(v))schema_bad(c);yyjson_arr_foreach(v,j,m,sub){check(c,sub,depth+1);}}
 key="$schema";v=yyjson_obj_get(s,key);if(v&&!eq(js(v),"https://json-schema.org/draft/2020-12/schema")&&!eq(js(v),"https://json-schema.org/draft/2020-12/schema#"))schema_bad(c);
}
static int equal_json(Val *v,yyjson_val *j){
 size_t i,n;yyjson_val *x;
 if(yyjson_is_null(j))return iskind(v,"null");
 if(yyjson_is_bool(j))return iskind(v,"boolean")&&eq(v->text,yyjson_get_bool(j)?"true":"false");
 if(yyjson_is_str(j))return iskind(v,"string")&&same(v->text,js(j));
 if(yyjson_is_num(j)){if(!iskind(v,"number"))return 0;return strtod(v->text.p,NULL)==yyjson_get_num(j);}
 if(yyjson_is_arr(j)){if(!iskind(v,"array")||v->ni!=yyjson_arr_size(j))return 0;
  yyjson_arr_foreach(j,i,n,x)if(!equal_json(v->items[i].v,x))return 0;return 1;}
 if(yyjson_is_obj(j)){yyjson_obj_iter it=yyjson_obj_iter_with(j);yyjson_val *k;
  if(!iskind(v,"object")||v->np!=yyjson_obj_size(j))return 0;
  while((k=yyjson_obj_iter_next(&it))){Val *p=prop(v,js(k));if(!p||!equal_json(p,yyjson_obj_iter_get_val(k)))return 0;}return 1;}
 return 0;
}
static int walk(Ctx *,Val *,yyjson_val *,yyjson_val *,const char *,Issue *,size_t);
static int trial(Ctx *c,Val *v,yyjson_val *s,yyjson_val *root,const char *p,size_t depth){
 Issue tmp={0};return walk(c,v,s,root,p,&tmp,depth);
}
static int no(Issue *e,const char *p,const char *key){e->path=p;e->key=key;return 0;}
static Str json_pattern(Ctx *c,Str p){
 Buf b={c,0,0,0};size_t i;
 for(i=0;i<p.n;i++){if(p.p[i]=='\\'&&i+1<p.n&&p.p[i+1]=='d'){puts_k(&b,"[0-9]");i++;}
  else if(p.p[i]=='\\'&&i+1<p.n&&p.p[i+1]=='w'){puts_k(&b,"[A-Za-z0-9_]");i++;}
  else putn(&b,p.p+i,1);}
 return slice(b.p,b.n);
}
static int walk(Ctx *c,Val *v,yyjson_val *s,yyjson_val *root,const char *p,Issue *e,size_t depth){
 yyjson_val *x,*sub,*k;size_t i,n;
 if(++c->charged>c->applications||depth>c->nesting*2)fail_k(c,"RESOURCE","validate","schema application limit",0,0);
 if(yyjson_is_bool(s))return yyjson_get_bool(s)?1:no(e,p,"schema");
 if(!yyjson_is_obj(s))schema_bad(c);
 for(i=0;i<2;i++){x=yyjson_obj_get(s,i?"$dynamicRef":"$ref");if(x){
  Str ref=js(x);yyjson_val *target=NULL;
  if(ref.n&&ref.p[0]=='#'){
   if(ref.n==1)target=root;
   else if(ref.p[1]=='/')target=yyjson_ptr_get(root,ref.p+1);
   else {yyjson_val *anchor=yyjson_obj_get(root,"$dynamicAnchor");if(same(js(anchor),slice(ref.p+1,ref.n-1)))target=root;}
   if(!target)schema_bad(c);
  }else fail_k(c,"AUTHORITY","schema","schema access denied",0,0);
  if(!walk(c,v,target,root,p,e,depth+1))return 0;
 }}
 x=yyjson_obj_get(s,"type");if(x){int ok=0;
  if(yyjson_is_str(x))ok=type_ok(js(x),v);else yyjson_arr_foreach(x,i,n,sub)if(type_ok(js(sub),v))ok=1;
  if(!ok)return no(e,p,"type");}
 x=yyjson_obj_get(s,"const");if(x&&!equal_json(v,x))return no(e,p,"const");
 x=yyjson_obj_get(s,"enum");if(x){int ok=0;yyjson_arr_foreach(x,i,n,sub)if(equal_json(v,sub))ok=1;if(!ok)return no(e,p,"enum");}
 {static const char *keys[]={"allOf","anyOf","oneOf"};size_t q;
  for(q=0;q<3;q++)if((x=yyjson_obj_get(s,keys[q]))){size_t matches=0;
   yyjson_arr_foreach(x,i,n,sub){int ok=trial(c,v,sub,root,p,depth+1);if(ok)matches++;else if(q==0)return walk(c,v,sub,root,p,e,depth+1);}
   if((q==1&&!matches)||(q==2&&matches!=1))return no(e,p,keys[q]);}}
 x=yyjson_obj_get(s,"not");if(x&&trial(c,v,x,root,p,depth+1))return no(e,p,"not");
 x=yyjson_obj_get(s,"if");if(x){int yes=trial(c,v,x,root,p,depth+1);sub=yyjson_obj_get(s,yes?"then":"else");if(sub&&!walk(c,v,sub,root,p,e,depth+1))return 0;}
 if(iskind(v,"number")){
  static const char *keys[]={"minimum","maximum","exclusiveMinimum","exclusiveMaximum"};double a=strtod(v->text.p,NULL);
  for(i=0;i<4;i++)if((x=yyjson_obj_get(s,keys[i]))){double b=yyjson_get_num(x);
   if((i==0&&a<b)||(i==1&&a>b)||(i==2&&a<=b)||(i==3&&a>=b))return no(e,p,keys[i]);}
 }
 if(iskind(v,"string")){size_t len=0,pos=0;while(pos<v->text.n){utf_k(v->text.p,v->text.n,&pos);len++;}
  x=yyjson_obj_get(s,"minLength");if(x&&len<yyjson_get_uint(x))return no(e,p,"minLength");
  x=yyjson_obj_get(s,"maxLength");if(x&&len>yyjson_get_uint(x))return no(e,p,"maxLength");
  x=yyjson_obj_get(s,"pattern");if(x&&!pattern_search_k(c,json_pattern(c,js(x)),v->text))return no(e,p,"pattern");
 }
 if(iskind(v,"object")){
  x=yyjson_obj_get(s,"required");yyjson_arr_foreach(x,i,n,sub)if(!prop(v,js(sub)))return no(e,path_add(c,p,js(sub),0,0),"required");
  x=yyjson_obj_get(s,"properties");for(i=0;i<v->np;i++){Str name=v->props[i].name.local;const char *child=path_add(c,p,name,0,0);
   sub=yyjson_obj_getn(x,name.p,name.n);if(sub&&!walk(c,v->props[i].v,sub,root,child,e,depth+1))return 0;
   if(!sub){yyjson_val *extra=yyjson_obj_get(s,"additionalProperties");
    if(extra&&yyjson_is_false(extra))return no(e,p,"additionalProperties");
    if(extra&&!yyjson_is_bool(extra)&&!walk(c,v->props[i].v,extra,root,child,e,depth+1))return 0;
    extra=yyjson_obj_get(s,"unevaluatedProperties");
    if(extra){yyjson_val *all=yyjson_obj_get(s,"allOf");int evaluated=0;
     yyjson_arr_foreach(all,n,depth,sub){if(yyjson_obj_getn(yyjson_obj_get(sub,"properties"),name.p,name.n))evaluated=1;}
     if(!evaluated&&yyjson_is_false(extra))return no(e,p,"unevaluatedProperties");}
   }
  }
 }
 if(iskind(v,"array")){
  x=yyjson_obj_get(s,"prefixItems");for(i=0;i<v->ni;i++){
   sub=yyjson_arr_get(x,i);if(!sub)sub=yyjson_obj_get(s,"items");
   if(sub&&!walk(c,v->items[i].v,sub,root,path_add(c,p,str(""),1,i),e,depth+1))return 0;
  }
  x=yyjson_obj_get(s,"contains");if(x){int found=0;for(i=0;i<v->ni;i++)if(trial(c,v->items[i].v,x,root,p,depth+1))found=1;if(!found)return no(e,p,"contains");}
  x=yyjson_obj_get(s,"minItems");if(x&&v->ni<yyjson_get_uint(x))return no(e,p,"minItems");
  x=yyjson_obj_get(s,"maxItems");if(x&&v->ni>yyjson_get_uint(x))return no(e,p,"maxItems");
 }
 (void)k;return 1;
}
void json_validate_k(Ctx *c,Val *v,yyjson_val *s){
 Issue e={0};if(!s)schema_bad(c);check(c,s,0);represent(c,v,0);
 if(!walk(c,v,s,s,"",&e,0)){c->path=e.path;c->constraint=e.key;fail_k(c,"VALIDATION","validate","constraint failed",0,0);}
}
