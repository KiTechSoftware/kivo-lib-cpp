#include "internal.h"
static Val *get(Val *v,const char *key){size_t i;if(!v||strcmp(v->kind,"object"))return NULL;
 for(i=0;i<v->np;i++)if(!v->props[i].name.uri.n&&eq(v->props[i].name.local,key))return v->props[i].v;return NULL;}
static Val *named(Entry *a,size_t n,Name key){size_t i;for(i=0;i<n;i++)if(name_eq(a[i].name,key))return a[i].v;return NULL;}
static int type(Val *t,Val *v){
 if(!t)return 1;if(!strcmp(t->kind,"array")){size_t i;for(i=0;i<t->ni;i++)if(type(t->items[i].v,v))return 1;return 0;}
 if(strcmp(t->kind,"string"))return 0;
 if(eq(t->text,"integer")||eq(t->text,"decimal")){
  int integral;if(strcmp(v->kind,"number"))return 0;
  integral=integer_k(v->text);
  return eq(t->text,"integer")?integral:!integral;}
 return eq(t->text,v->kind);
}
static void invalid(Ctx *c,const char *key,const char *path){
 Violation *v=(Violation*)alloca_k(c,sizeof(*v));v->key=key;v->path=path;v->next=c->issues;c->issues=v;c->nissues++;
}
static const char *path_add(Ctx *c,const char *path,const char *kind,Name name,size_t index){
 Buf b={c,0,0,0};char tmp[40];puts_k(&b,path);if(b.n)puts_k(&b,",");
 puts_k(&b,"{\"kind\":");quote_k(&b,str(kind),1);
 if(!strcmp(kind,"index")){sprintf(tmp,"%lu",(unsigned long)index);puts_k(&b,",\"index\":");puts_k(&b,tmp);}
 else{puts_k(&b,",\"name\":{\"local\":");quote_k(&b,name.local,1);
  if(name.uri.n){puts_k(&b,",\"namespace\":");quote_k(&b,name.uri,1);}puts_k(&b,"}");}
 puts_k(&b,"}");return b.p;
}
static double numeric(Val *v){return strtod(v->text.p?v->text.p:"0",NULL);}
static size_t chars(Str s){size_t i=0,n=0;while(i<s.n){utf_k(s.p,s.n,&i);n++;}return n;}
static int truth(Val *v){return v&&!strcmp(v->kind,"boolean")&&eq(v->text,"true");}
static Name dep_name(Val *s,Str text){
 Name n={{0},text};const char *colon=(const char*)memchr(text.p,':',text.n);size_t i;
 if(colon){Str prefix=slice(text.p,(size_t)(colon-text.p));n.local=slice(colon+1,text.n-prefix.n-1);
  for(i=0;i<s->nb;i++)if(same(prefix,s->bindings[i].name.local)){n.uri=s->bindings[i].v->text;break;}}
 return n;
}
static void walk(Ctx *c,Val *v,Val *s,const char *path,size_t depth){
 size_t i;Val *x,*y,*map;
 if(depth>c->nesting||++c->charged>c->applications)fail_k(c,"RESOURCE","validate","schema application limit",0,0);
 if(strcmp(s->kind,"object"))fail_k(c,"SCHEMA","schema","schema must be an object",0,0);
 x=get(s,"type");if(x&&!type(x,v))invalid(c,"type",path);
 x=get(s,"enum");if(x&&!strcmp(x->kind,"array")){
  Buf a={c,0,0,0};int found=0;canonical_k(c,&a,v);
  for(i=0;i<x->ni;i++){Buf b={c,0,0,0};canonical_k(c,&b,x->items[i].v);if(same(slice(a.p,a.n),slice(b.p,b.n)))found=1;}
  if(!found)invalid(c,"enum",path);
 }
 if(!strcmp(v->kind,"number")){
  static const char *keys[]={"minimum","maximum","exclusiveMinimum","exclusiveMaximum"};
  for(i=0;i<4;i++)if((x=get(s,keys[i]))){double a=numeric(v),b=numeric(x);
   if((i==0&&a<b)||(i==1&&a>b)||(i==2&&a<=b)||(i==3&&a>=b))invalid(c,keys[i],path);}
 }
 if(!strcmp(v->kind,"string")||!strcmp(v->kind,"array")){
  int arr=!strcmp(v->kind,"array");size_t n=arr?v->ni:chars(v->text);
  const char *lo=arr?"minItems":"minLength",*hi=arr?"maxItems":"maxLength";
  if((x=get(s,lo))&&(double)n<numeric(x))invalid(c,lo,path);
  if((x=get(s,hi))&&(double)n>numeric(x))invalid(c,hi,path);
 }
 x=get(s,"pattern");if(x&&!strcmp(v->kind,"string")&&!pattern_search_k(c,x->text,v->text))invalid(c,"pattern",path);
 if(!strcmp(v->kind,"object")){
  map=get(s,"properties");
  if(map)for(i=0;i<map->np;i++){Name n=map->props[i].name;Val *sub=map->props[i].v;
   x=named(v->props,v->np,n);if(!x&&truth(get(sub,"required")))invalid(c,"required",path_add(c,path,"property",n,0));
   if(x)walk(c,x,sub,path_add(c,path,"property",n,0),depth+1);}
  if(get(s,"additionalProperties")&&!truth(get(s,"additionalProperties")))
   for(i=0;i<v->np;i++)if(!map||!named(map->props,map->np,v->props[i].name))invalid(c,"additionalProperties",path_add(c,path,"property",v->props[i].name,0));
  map=get(s,"dependentRequired");if(map)for(i=0;i<map->np;i++)if(named(v->props,v->np,map->props[i].name)){
   size_t j;Val *deps=map->props[i].v;for(j=0;j<deps->ni;j++){Name n=dep_name(s,deps->items[j].v->text);
    if(!named(v->props,v->np,n))invalid(c,"dependentRequired",path_add(c,path,"property",n,0));}}
 }
 map=get(s,"attributes");if(map)for(i=0;i<map->np;i++){
  Name n=map->props[i].name;Val *sub=map->props[i].v;x=named(v->attrs,v->na,n);
  if(!x&&truth(get(sub,"required")))invalid(c,"required",path_add(c,path,"attribute",n,0));
  if(x)walk(c,x,sub,path_add(c,path,"attribute",n,0),depth+1);}
 if(get(s,"additionalAttributes")&&!truth(get(s,"additionalAttributes")))
  for(i=0;i<v->na;i++)if(!map||!named(map->props,map->np,v->attrs[i].name))invalid(c,"additionalAttributes",path_add(c,path,"attribute",v->attrs[i].name,0));
 if(!strcmp(v->kind,"array")){
  x=get(s,"items");if(x)for(i=0;i<v->ni;i++)walk(c,v->items[i].v,x,path_add(c,path,"index",Name{},i),depth+1);
  if(truth(get(s,"uniqueItems")))for(i=0;i<v->ni;i++){
   size_t j;Buf a={c,0,0,0};canonical_k(c,&a,v->items[i].v);
   for(j=0;j<i;j++){Buf b={c,0,0,0};if(v->items[i].named!=v->items[j].named||(v->items[i].named&&!name_eq(v->items[i].name,v->items[j].name)))continue;canonical_k(c,&b,v->items[j].v);if(same(slice(a.p,a.n),slice(b.p,b.n)))invalid(c,"uniqueItems",path);}
  }
  y=get(s,"elementNames");
  for(i=0;i<v->ni;i++)if(v->items[i].named){
   Val *sub=y?named(y->props,y->np,v->items[i].name):NULL;
   if(sub)walk(c,v->items[i].v,sub,path_add(c,path,"index",Name{},i),depth+1);
   else if(get(s,"additionalElementNames")&&!truth(get(s,"additionalElementNames")))invalid(c,"additionalElementNames",path_add(c,path,"index",Name{},i));
  }
 }
}
void validate_native_k(Ctx *c,Val *v,Val *schema){
 check_schema_k(c,schema,0,0);walk(c,v,schema,"",0);
}
