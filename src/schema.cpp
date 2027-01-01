#include "internal.h"
static Val *get(Val *v,const char *k){size_t i;if(!v||strcmp(v->kind,"object"))return NULL;
 for(i=0;i<v->np;i++)if(!v->props[i].name.uri.n&&eq(v->props[i].name.local,k))return v->props[i].v;return NULL;}
static void bad(Ctx *c){fail_k(c,"SCHEMA","schema","invalid native schema",0,0);}
static int kind(Val *v,const char *s){return v&&!strcmp(v->kind,s);}
static int known(Str s,const char **keys){size_t i;for(i=0;keys[i];i++)if(eq(s,keys[i]))return 1;return 0;}
static const char *types[]={"object","array","string","number","integer","decimal","boolean","null",NULL};
static const char *keys[]={"type","attributes","additionalAttributes","required","enum","default","properties","additionalProperties","dependentRequired","minimum","maximum","exclusiveMinimum","exclusiveMaximum","minLength","maxLength","pattern","minItems","maxItems","uniqueItems","items","elementNames","additionalElementNames",NULL};
static const char *number_keys[]={"minimum","maximum","exclusiveMinimum","exclusiveMaximum",NULL};
static const char *size_keys[]={"minLength","maxLength","minItems","maxItems",NULL};
static const char *bool_keys[]={"required","additionalProperties","additionalAttributes","additionalElementNames","uniqueItems",NULL};
static int has_type(Val *t,const char *s){size_t i;if(!t)return 1;if(kind(t,"string"))return eq(t->text,s);
 if(kind(t,"array"))for(i=0;i<t->ni;i++)if(eq(t->items[i].v->text,s))return 1;return 0;}
static int integer(Val *v){return kind(v,"number")&&integer_k(v->text);}
static Name dependency(Ctx *c,Val *s,Val *v){
 Name n={{0},{0}};const char *colon=(const char*)memchr(v->text.p,':',v->text.n);size_t i;
 n.local=v->text;if(!colon)return n;
 {Str prefix=slice(v->text.p,(size_t)(colon-v->text.p));n.local=slice(colon+1,v->text.n-prefix.n-1);
  for(i=0;i<s->nb;i++)if(same(prefix,s->bindings[i].name.local)){n.uri=s->bindings[i].v->text;return n;}}
 bad(c);return n;
}
void check_schema_k(Ctx *c,Val *s,int child,size_t depth){
 size_t i,j;Val *t,*x;int type_obj=0,type_num=0,type_str=0,type_arr=0;
 if(depth>c->nesting)fail_k(c,"RESOURCE","schema","schema nesting exceeded",0,0);
 if(!kind(s,"object"))bad(c);
 t=get(s,"type");
 if(t){size_t n=kind(t,"array")?t->ni:1;if(!n||(!kind(t,"array")&&!kind(t,"string")))bad(c);
  for(i=0;i<n;i++){Val *a=kind(t,"array")?t->items[i].v:t;if(!kind(a,"string")||!known(a->text,types))bad(c);
   if(kind(t,"array"))for(j=0;j<i;j++)if(same(a->text,t->items[j].v->text))bad(c);}
 }
 type_obj=has_type(t,"object");type_num=has_type(t,"number")||has_type(t,"integer")||has_type(t,"decimal");
 type_str=has_type(t,"string");type_arr=has_type(t,"array");
 for(i=0;i<s->np;i++){Name n=s->props[i].name;Str k=n.local;Val *v=s->props[i].v;
  if(n.uri.n||!known(k,keys))bad(c);
  if(known(k,number_keys)&&(!type_num||!kind(v,"number")))bad(c);
  if(known(k,size_keys)&&(!integer(v)||strtod(v->text.p,NULL)<0))bad(c);
  if((eq(k,"minLength")||eq(k,"maxLength")||eq(k,"pattern"))&&!type_str)bad(c);
  if((eq(k,"minItems")||eq(k,"maxItems")||eq(k,"uniqueItems")||eq(k,"items")||eq(k,"elementNames")||eq(k,"additionalElementNames"))&&!type_arr)bad(c);
  if((eq(k,"properties")||eq(k,"additionalProperties")||eq(k,"dependentRequired"))&&!type_obj)bad(c);
  if(known(k,bool_keys)&&!kind(v,"boolean"))bad(c);
  if(eq(k,"required")&&!child)bad(c);
  if(eq(k,"pattern")){if(!kind(v,"string"))bad(c);pattern_check_k(c,v->text);}
  if(eq(k,"properties")||eq(k,"attributes")||eq(k,"elementNames")){
   if(!kind(v,"object"))bad(c);for(j=0;j<v->np;j++)check_schema_k(c,v->props[j].v,!eq(k,"elementNames"),depth+1);}
  if(eq(k,"items"))check_schema_k(c,v,0,depth+1);
  if(eq(k,"enum")){if(!kind(v,"array")||!v->ni)bad(c);
   for(j=0;j<v->ni;j++){size_t z;Buf a={c,0,0,0};if(v->items[j].named)bad(c);canonical_k(c,&a,v->items[j].v);
    for(z=0;z<j;z++){Buf b={c,0,0,0};canonical_k(c,&b,v->items[z].v);if(same(slice(a.p,a.n),slice(b.p,b.n)))bad(c);}}}
  if(eq(k,"dependentRequired")){if(!kind(v,"object"))bad(c);
   for(j=0;j<v->np;j++){Val *a=v->props[j].v;size_t z,w;if(!kind(a,"array"))bad(c);
    for(z=0;z<a->ni;z++){Val *x=a->items[z].v;Name n;if(!kind(x,"string"))bad(c);n=dependency(c,s,x);
     for(w=0;w<z;w++)if(name_eq(n,dependency(c,s,a->items[w].v)))bad(c);}}}
 }
 {static const char *pairs[][2]={{"minLength","maxLength"},{"minItems","maxItems"},{"minimum","maximum"},
  {"exclusiveMinimum","maximum"},{"minimum","exclusiveMaximum"},{"exclusiveMinimum","exclusiveMaximum"}};
  for(i=0;i<sizeof(pairs)/sizeof(*pairs);i++){Val *a=get(s,pairs[i][0]),*b=get(s,pairs[i][1]);
   if(a&&b){double x=strtod(a->text.p,NULL),y=strtod(b->text.p,NULL);if(x>y||(x==y&&i>=3))bad(c);}}}
 x=get(s,"default");if(x&&t){
  int ok=has_type(t,x->kind);
  if(kind(x,"number"))ok=ok||has_type(t,integer(x)?"integer":"decimal");
  if(!ok)bad(c);
 }
}
