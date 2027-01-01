#include "internal.h"
static Str js(yyjson_val *v){return yyjson_is_str(v)?slice(yyjson_get_str(v),yyjson_get_len(v)):str("");}
static int matches(yyjson_val *v,Str s){return yyjson_is_str(v)&&same(js(v),s);}
static Str resource(Ctx *c,yyjson_val *req,Str path){
 yyjson_val *auth=yyjson_obj_get(yyjson_obj_get(req,"authority"),"schemas"),*a,*rs=yyjson_obj_get(req,"resources"),*r;
 size_t i,n;int allowed=0;
 yyjson_arr_foreach(auth,i,n,a)if(matches(a,path))allowed=1;
 if(!allowed)fail_k(c,"AUTHORITY","schema","schema access denied",0,0);
 yyjson_arr_foreach(rs,i,n,r)if(matches(yyjson_obj_get(r,"identity"),path)&&
  eq(js(yyjson_obj_get(r,"kind")),"schema"))return js(yyjson_obj_get(r,"content"));
 fail_k(c,"IMPORT","schema","schema unavailable",0,0);return str("");
}
static yyjson_val *json_doc(Ctx *c,Str text){
 yyjson_doc *d;if(text.n>c->source_limit)fail_k(c,"RESOURCE","schema","schema source limit exceeded",0,0);
 if(c->ndocs==c->cdocs){size_t cap=c->cdocs?c->cdocs*2:4;yyjson_doc **p=(yyjson_doc**)alloca_k(c,cap*sizeof(*p));
  if(c->ndocs)memcpy(p,c->docs,c->ndocs*sizeof(*p));c->docs=p;c->cdocs=cap;}
 d=yyjson_read(text.p,text.n,0);if(!d)fail_k(c,"SCHEMA","schema","invalid JSON schema",0,0);
 c->docs[c->ndocs++]=d;return yyjson_doc_get_root(d);
}
static void native(Ctx *c,Val *v,Str source,yyjson_val *req,int check){
 size_t n=c->ns;Val *s=resolve_k(c,parse_k(c,lex_k(c,source)),req);c->ns=n;
 if(check)check_schema_k(c,s,0,0);else validate_native_k(c,v,s);
}
void schemas_k(Ctx *c,Val *v,yyjson_val *req,int check){
 size_t i,n;yyjson_val *list=yyjson_obj_get(req,"schemas"),*s;
 for(i=0;i<c->ns;i++){
  if(c->schemas[i]){if(check)check_schema_k(c,c->schemas[i],0,0);else validate_native_k(c,v,c->schemas[i]);}
  else {Str text=resource(c,req,c->schema_paths[i]);native(c,v,text,req,check);}
 }
 yyjson_arr_foreach(list,i,n,s){
  Str format=js(yyjson_obj_get(s,"format"));yyjson_val *inline_v=yyjson_obj_get(s,"inline"),*loc=yyjson_obj_get(s,"resource");Str text={0};
  if(loc)text=resource(c,req,js(loc));
  if(eq(format,"kivo")){
   if(!loc&&!yyjson_is_str(inline_v))fail_k(c,"SCHEMA","schema","invalid native schema",0,0);
   native(c,v,loc?text:js(inline_v),req,check);
  }else if(eq(format,"json")){
   yyjson_val *j=loc?json_doc(c,text):inline_v;
   yyjson_val *mapping=yyjson_obj_get(req,"mapping");
   if(!eq(js(mapping),"json-compatible")){
    yyjson_val *profile=yyjson_obj_get(mapping,"profile");
    if(!eq(js(profile),"json-compatible"))fail_k(c,"REPRESENTATION","validate","JSON mapping required",0,0);
   }
   json_validate_k(c,v,j);
  }else fail_k(c,"SCHEMA","schema","unknown schema format",0,0);
 }
 if(!check&&c->nissues)fail_k(c,"VALIDATION","validate","constraint failed",0,0);
}
