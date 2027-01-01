#include "internal.h"
typedef struct Binding Binding;
typedef struct Scope Scope;
typedef struct Link { Str key; void *value; struct Link *next; } Link;
struct Binding { Node *node;Scope *scope;int state;Val *value; };
struct Scope { Scope *parent;Link *defs,*ns,*aliases;Str identity; };
typedef struct {Link *exports;size_t height;} Cached;
typedef struct {Ctx *c;yyjson_val *request;Link *active,*cache;size_t imported,depth,evaldepth,bytes,tokens,heights[66]; } R;
typedef struct {Val *value;Link *exports;} Result;
static void err(R *r,const char *code,const char *msg){fail_k(r->c,code,"resolve",msg,0,0);}
static void *lookup(Link *l,Str k){for(;l;l=l->next)if(same(l->key,k))return l->value;return NULL;}
static void add(R *r,Link **l,Str k,void *v){Link *x=(Link*)alloca_k(r->c,sizeof(*x));x->key=k;x->value=v;x->next=*l;*l=x;}
static void *find(Scope *s,Str k,int kind){for(;s;s=s->parent){void *v=lookup(kind==0?s->defs:kind==1?s->ns:s->aliases,k);if(v)return v;}return NULL;}
static Name expand(R *r,Scope *s,Name n){if(n.uri.n){Str *uri=(Str*)find(s,n.uri,1);if(!uri)err(r,"NAMESPACE","unknown namespace");n.uri=*uri;}return n;}
static void charge(R *r,size_t n){if(n>r->c->visits-r->c->count)err(r,"RESOURCE","resolution budget exceeded");r->c->count+=n;}
static Val *newval(R *r,const char *kind){Val *v=(Val*)alloca_k(r->c,sizeof(*v));v->kind=kind;return v;}
static Val *get(Entry *a,size_t n,Name k){size_t i;for(i=0;i<n;i++)if(name_eq(a[i].name,k))return a[i].v;return NULL;}
static void entry(R *r,Val *v,Name n,Val *x,int attr,int override){
 Entry **a=attr?&v->attrs:&v->props;size_t *len=attr?&v->na:&v->np,*cap=attr?&v->ca:&v->cp,i;
 for(i=0;i<*len;i++)if(name_eq((*a)[i].name,n)){if(!override)err(r,"DUPLICATE","duplicate name");(*a)[i].v=x;return;}
 if(override)err(r,"REFERENCE","override target missing");
 if(*len==*cap){size_t z=*cap?*cap*2:4;Entry *p=(Entry*)alloca_k(r->c,z*sizeof(*p));if(*len)memcpy(p,*a,*len*sizeof(*p));*a=p;*cap=z;}
 (*a)[*len].name=n;(*a)[(*len)++].v=x;
}
static void item(R *r,Val *v,Name n,int named,Val *x){
 if(v->ni==v->ci){size_t z=v->ci?v->ci*2:4;Item *p=(Item*)alloca_k(r->c,z*sizeof(*p));if(v->ni)memcpy(p,v->items,v->ni*sizeof(*p));v->items=p;v->ci=z;}
 v->items[v->ni].name=n;v->items[v->ni].named=named;v->items[v->ni++].v=x;
}
static Val *eval(R *,Scope *,Node *);
static Val *binding(R *r,Binding *b){
 if(!b)err(r,"REFERENCE","missing definition");if(b->state==1)err(r,"CYCLE","circular reference");
 if(!b->state){b->state=1;b->value=eval(r,b->scope,b->node);b->state=2;}return b->value;
}
static void copied(R *r,Val *v,size_t depth){
 size_t i;if(depth>r->c->nesting)err(r,"RESOURCE","value nesting exceeded");charge(r,1);
 for(i=0;i<v->na;i++)copied(r,v->attrs[i].v,depth+1);
 for(i=0;i<v->np;i++)copied(r,v->props[i].v,depth+1);
 for(i=0;i<v->ni;i++)copied(r,v->items[i].v,depth+1);
}
static void copy_charge(R *r,Val *v){
 Buf b={r->c,0,0,0};copied(r,v,0);canonical_k(r->c,&b,v);
 if(b.n>r->c->expansion-r->c->expanded)err(r,"RESOURCE","expansion budget exceeded");
 r->c->expanded+=b.n;
}
static Val *reference(R *r,Scope *s,Ref *ref,int spread){
 Binding *b;Val *v;Step *t;Link *alias=NULL;
 if(ref->alias.n)alias=(Link*)find(s,ref->alias,2);
 b=(Binding*)(ref->alias.n?lookup(alias,ref->name):find(s,ref->name,0));v=binding(r,b);
 for(t=ref->steps;t;t=t->next){
  if(t->kind==99){if(strcmp(v->kind,"array")||t->index>=v->ni)err(r,"REFERENCE","invalid index");v=v->items[t->index].v;}
  else{Name n=expand(r,s,t->name);v=t->kind==ATTR?get(v->attrs,v->na,n):get(v->props,v->np,n);if(!v)err(r,"REFERENCE","missing selector");}
 }
 if(!spread)copy_charge(r,v);
 else if(!strcmp(v->kind,"object")){size_t i;for(i=0;i<v->np;i++)copy_charge(r,v->props[i].v);}
 else if(!strcmp(v->kind,"array")){size_t i;for(i=0;i<v->ni;i++)copy_charge(r,v->items[i].v);}
 return v;
}
static int json_eq(yyjson_val *v,Str s){return yyjson_is_str(v)&&yyjson_get_len(v)==s.n&&!memcmp(yyjson_get_str(v),s.p,s.n);}
static int allowed(R *r,const char *kind,Str id){
 yyjson_val *auth=yyjson_obj_get(r->request,"authority"),*a=yyjson_obj_get(auth,kind),*v;size_t i,m;
 yyjson_arr_foreach(a,i,m,v)if(json_eq(v,id))return 1;return 0;
}
static Str json_str(yyjson_val *v){return yyjson_is_str(v)?slice(yyjson_get_str(v),yyjson_get_len(v)):str("");}
static Result document(R *,Str,Str);
static Str path_k(R *r,Str raw){
 Buf b={r->c,0,0,0};puts_s(&b,raw);if(raw.n<5||memcmp(raw.p+raw.n-5,".kivo",5))puts_k(&b,".kivo");return slice(b.p,b.n);
}
static Link *imported(R *r,Scope *s,Str path){
 yyjson_val *res=yyjson_obj_get(r->request,"resources"),*v;size_t i,n,h;Str p=path_k(r,path),id={0},content={0};Cached *a;Result result;
 if(!path.n)err(r,"AUTHORITY","empty import path");
 /* Resource identity and authorization are supplied explicitly by the caller. */
 yyjson_arr_foreach(res,i,n,v){
  Str k=json_str(yyjson_obj_get(v,"kind"));Str key=json_str(yyjson_obj_get(v,"identity"));
  if(eq(k,"import")&&same(key,p)){id=key;content=json_str(yyjson_obj_get(v,"content"));break;}
 }
 if(!allowed(r,"imports",p))err(r,"AUTHORITY","external access denied");
 if(!id.n)err(r,"IMPORT","resource unavailable");
 if(lookup(r->active,id))err(r,"CYCLE","circular import");
 a=(Cached*)lookup(r->cache,id);if(a){
  h=1+a->height;if(r->depth+h>r->c->import_depth)err(r,"RESOURCE","import depth exceeded");
  if(h>r->heights[r->depth])r->heights[r->depth]=h;return a->exports;
 }
 if(++r->imported>r->c->import_docs||++r->depth>r->c->import_depth)err(r,"RESOURCE","import limit exceeded");
 r->heights[r->depth]=0;
 add(r,&r->active,id,(void*)1);result=document(r,content,id);r->active=r->active->next;
 h=r->heights[r->depth];r->depth--;a=(Cached*)alloca_k(r->c,sizeof(*a));a->exports=result.exports;a->height=h;
 if(1+h>r->heights[r->depth])r->heights[r->depth]=1+h;
 add(r,&r->cache,id,a);(void)s;return result.exports;
}
static void collect(R *r,Scope *s,Stmt *st){
 Stmt *t;for(t=st;t;t=t->next){
  if(t->kind==DEFINE){Binding *b;if(lookup(s->defs,t->name.local))err(r,"DUPLICATE","duplicate definition");
   b=(Binding*)alloca_k(r->c,sizeof(*b));b->scope=s;b->node=t->v;add(r,&s->defs,t->name.local,b);}
  if(t->kind==NAMESPACE){Str *uri;if(lookup(s->ns,t->name.local))err(r,"DUPLICATE","duplicate namespace");
   {size_t j=0;Str u=t->path;
    if(!u.n||!isalpha((unsigned char)u.p[0]))err(r,"NAMESPACE","namespace must be absolute URI");
    while(j<u.n&&(isalnum((unsigned char)u.p[j])||strchr("+.-",u.p[j])))j++;
    if(j>=u.n||u.p[j]!=':')err(r,"NAMESPACE","namespace must be absolute URI");
    for(j++;j<u.n;j++){unsigned char x=(unsigned char)u.p[j];
     if(x>=128||!(isalnum(x)||strchr("-._~:/?#[]@!$&'()*+,;=%",x)))err(r,"NAMESPACE","invalid URI");
     if(x=='%'){if(j+2>=u.n||!isxdigit((unsigned char)u.p[j+1])||!isxdigit((unsigned char)u.p[j+2]))err(r,"NAMESPACE","invalid URI");j+=2;}}
   }
   uri=(Str*)alloca_k(r->c,sizeof(*uri));*uri=t->path;add(r,&s->ns,t->name.local,uri);}
 }
 for(t=st;t;t=t->next)if(t->kind==IMPORT){Link *pub=imported(r,s,t->path);size_t i;
  if(t->alias.n){if(lookup(s->aliases,t->alias))err(r,"DUPLICATE","duplicate import alias");add(r,&s->aliases,t->alias,pub);}
  for(i=0;i<t->nn;i++){void *b=lookup(pub,t->names[i]);if(!b)err(r,"IMPORT","definition is not public");
   if(lookup(s->defs,t->names[i]))err(r,"DUPLICATE","import name collision");add(r,&s->defs,t->names[i],b);}
 }
}
static Val *members(R *r,Scope *s,Stmt *st,int root){
 Val *v=newval(r,"object");Stmt *t;
 for(t=st;t;t=t->next){Name n;Val *x;
  switch(t->kind){
  case DEFINE:binding(r,(Binding*)lookup(s->defs,t->name.local));break;
  case ROOT:return eval(r,s,t->v);
  case SCHEMA:if(root){Ctx *c=r->c;if(c->ns==c->cs){size_t cap=c->cs?c->cs*2:4;Val **a=(Val**)alloca_k(c,cap*sizeof(*a));Str *p=(Str*)alloca_k(c,cap*sizeof(*p));if(c->ns){memcpy(a,c->schemas,c->ns*sizeof(*a));memcpy(p,c->schema_paths,c->ns*sizeof(*p));}c->schemas=a;c->schema_paths=p;c->cs=cap;}c->schemas[c->ns]=t->v?eval(r,s,t->v):NULL;c->schema_paths[c->ns++]=t->path;}break;
  case PROP:case ATTR:case OVERRIDE:
   n=expand(r,s,t->name);x=eval(r,s,t->v);entry(r,v,n,x,t->kind==ATTR,t->kind==OVERRIDE);break;
  case SPREAD_ST:
   x=reference(r,s,t->ref,1);if(strcmp(x->kind,"object"))err(r,"REFERENCE","spread requires object");
   {size_t i;for(i=0;i<x->np;i++)entry(r,v,x->props[i].name,x->props[i].v,0,0);}break;
  default:break;
  }
 }
 {Scope *z;Link *l;size_t count=0;for(z=s;z;z=z->parent)for(l=z->ns;l;l=l->next)count++;
  if(count){v->bindings=(Entry*)alloca_k(r->c,count*sizeof(Entry));
   for(z=s;z;z=z->parent)for(l=z->ns;l;l=l->next){size_t i;Val *uri;
    for(i=0;i<v->nb;i++)if(same(v->bindings[i].name.local,l->key))break;
    if(i<v->nb)continue;uri=newval(r,"string");uri->text=*(Str*)l->value;
    v->bindings[v->nb].name.local=l->key;v->bindings[v->nb++].v=uri;
   }}
 }(void)root;return v;
}
static Val *eval_inner(R *r,Scope *s,Node *n){
 Val *v=NULL;Attr *a;charge(r,1);
 if(n->kind==SCALAR){const char *kind=n->t.k==NUMBER?"number":n->t.k==STRING||n->t.k==MULTI?"string":eq(n->text,"null")?"null":"boolean";
  v=newval(r,kind);v->text=n->t.k==NUMBER?number_k(r->c,n->text):n->text;
 }else if(n->kind==REF)v=reference(r,s,n->ref,0);
 else if(n->kind==OBJ){Scope *child=(Scope*)alloca_k(r->c,sizeof(*child));child->parent=s;child->identity=s->identity;
  collect(r,child,n->stmts);v=members(r,child,n->stmts,0);}
 else if(n->kind==ARR){Elem *e;v=newval(r,"array");for(e=n->items;e;e=e->next){
  if(e->v->kind==SPREAD_NODE){Val *x=reference(r,s,e->v->ref,1);size_t i;if(strcmp(x->kind,"array"))err(r,"REFERENCE","spread requires array");
   for(i=0;i<x->ni;i++)item(r,v,x->items[i].name,x->items[i].named,x->items[i].v);}
  else item(r,v,e->named?expand(r,s,e->name):e->name,e->named,eval(r,s,e->v));
 }}
 if(n->attrs){Val *copy=(Val*)alloca_k(r->c,sizeof(*copy));size_t i;*copy=*v;copy->attrs=NULL;copy->na=copy->ca=0;
  for(i=0;i<v->na;i++)entry(r,copy,v->attrs[i].name,v->attrs[i].v,1,0);
  for(a=n->attrs;a;a=a->next)entry(r,copy,expand(r,s,a->name),eval(r,s,a->v),1,0);v=copy;
 }return v;
}
static Val *eval(R *r,Scope *s,Node *n){
 Val *v;if(++r->evaldepth>256)err(r,"RESOURCE","evaluation depth exceeded");
 v=eval_inner(r,s,n);r->evaldepth--;return v;
}
static Result document(R *r,Str source,Str identity){
 Scope *s=(Scope*)alloca_k(r->c,sizeof(*s));Stmt *st=parse_k(r->c,lex_k(r->c,source)),*t;Result out={0};
 s->identity=identity;collect(r,s,st);out.value=members(r,s,st,1);
 for(t=st;t;t=t->next)if(t->pub){size_t i;if(t->kind==DEFINE)add(r,&out.exports,t->name.local,lookup(s->defs,t->name.local));
  if(t->kind==IMPORT)for(i=0;i<t->nn;i++)add(r,&out.exports,t->names[i],lookup(s->defs,t->names[i]));}
 return out;
}
Val *resolve_k(Ctx *c,Stmt *st,yyjson_val *request){
 R r={0};Scope s={0};r.c=c;r.request=request;s.identity=str("<input>");add(&r,&r.active,s.identity,(void*)1);
 collect(&r,&s,st);return members(&r,&s,st,1);
}
