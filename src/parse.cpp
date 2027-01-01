#include "internal.h"
typedef struct {Ctx *c;Tok *t;size_t n,i,depth;} P;
static Tok peek(P *p,size_t n){return p->t[p->i+n<p->n?p->i+n:p->n-1];}
static int is(P *p,int k){return peek(p,0).k==k;}
static Tok take(P *p){Tok t=peek(p,0);if(t.k!=END)p->i++;return t;}
static int accept(P *p,int k){if(is(p,k)){take(p);return 1;}return 0;}
static void bad(P *p,const char *msg){Tok t=peek(p,0);fail_k(p->c,"SYNTAX","parse",msg,t.a,t.b);}
static void need(P *p,int k){if(!accept(p,k))bad(p,"expected token");}
static int word(P *p,const char *s,size_t n){Tok t=peek(p,n);return t.k==ID&&eq(t.text,s);}
static void enter(P *p){if(++p->depth>p->c->nesting)fail_k(p->c,"RESOURCE","parse","nesting limit exceeded",peek(p,0).a,peek(p,0).b);}
static void lines(P *p){while(accept(p,NL)){}}
static void boundary(P *p,int root){
 int ok=0;while(accept(p,NL))ok=1;
 if(((root!=2)&&accept(p,';'))||(root!=1&&accept(p,','))){ok=1;lines(p);}
 if(!ok)bad(p,"expected separator");
}
static Name name(P *p){
 Tok a=take(p);Name n={{0},{0}};
 if(a.k!=ID&&a.k!=STRING)bad(p,"expected name");
 if(a.k==ID&&accept(p,':')){Tok b=take(p);if(b.k!=ID&&b.k!=STRING)bad(p,"expected qualified name");n.uri=a.text;n.local=b.text;}
 else n.local=a.text;return n;
}
static Ref *reference(P *p,Tok start){
 Ref *r=(Ref*)alloca_k(p->c,sizeof(*r));Tok t=take(p);size_t end=t.b;Step **tail=&r->steps;
 if(t.k!=ID||t.a!=start.b)bad(p,"reference must be contiguous");r->name=t.text;
 if(is(p,':')&&peek(p,0).a==end){Tok u;take(p);u=take(p);if(u.k!=ID||u.a!=end+1)bad(p,"invalid imported reference");r->alias=r->name;r->name=u.text;end=u.b;}
 while((is(p,'.')||is(p,'['))&&peek(p,0).a==end){
  Tok mark=take(p),u;Step *s=(Step*)alloca_k(p->c,sizeof(*s));int attr=accept(p,'@');s->kind=attr?ATTR:PROP;u=take(p);
  if(u.a!=mark.b+(attr?1:0))bad(p,"selector must be contiguous");
  if(mark.k=='.'){
   if(u.k!=ID)bad(p,"invalid selector");s->name.local=u.text;end=u.b;
   if(is(p,':')&&peek(p,0).a==end){Tok v;take(p);v=take(p);if((v.k!=ID&&v.k!=STRING)||v.a!=end+1)bad(p,"invalid selector");s->name.uri=u.text;s->name.local=v.text;end=v.b;}
  }else{
   if(u.k==STRING)s->name.local=u.text;
   else if(!attr&&u.k==NUMBER){size_t j,v=0;if(!u.raw.n||(u.raw.n>1&&u.raw.p[0]=='0'))bad(p,"invalid index");
    for(j=0;j<u.raw.n;j++){if(!isdigit((unsigned char)u.raw.p[j])||v>SIZE_MAX/10)bad(p,"invalid index");v=v*10+(unsigned)(u.raw.p[j]-'0');}s->kind=99;s->index=v;
   }else bad(p,"invalid selector");
   {Tok close=take(p);if(close.k!=']'||close.a!=u.b)bad(p,"invalid selector closing");end=close.b;}
  }
  *tail=s;tail=&s->next;
 }return r;
}
static Node *value(P *p);
static Stmt *statements(P *p,int end,int root);
static Attr *attrs(P *p){
 Attr *head=NULL,**tail=&head;need(p,'(');enter(p);lines(p);
 while(!is(p,')')){Attr *a=(Attr*)alloca_k(p->c,sizeof(*a));need(p,'@');a->name=name(p);
  {Attr *nested=is(p,'(')?attrs(p):NULL;need(p,'=');a->v=value(p);
   if(nested){Attr *z=nested;while(z->next)z=z->next;z->next=a->v->attrs;a->v->attrs=nested;}}
  *tail=a;tail=&a->next;if(!is(p,')'))boundary(p,2);
 }
 if(!head)bad(p,"empty attributes");take(p);p->depth--;return head;
}
static int replacement(P *p){
 size_t n=0;int k=peek(p,n++).k;
 if(k!=ID&&k!=STRING)return 0;
 if(k==ID&&peek(p,n).k==':'){n++;k=peek(p,n++).k;if(k!=ID&&k!=STRING)return 0;}
 return peek(p,n).k==ASSIGN;
}
static int named(P *p){
 size_t n=0,d=0;int k=peek(p,n++).k;if(k!=ID&&k!=STRING)return 0;
 if(peek(p,n).k==':'){n++;k=peek(p,n++).k;if(k!=ID&&k!=STRING)return 0;}
 if(peek(p,n).k=='('){do{k=peek(p,n++).k;if(k==END)return 0;if(k=='(')d++;if(k==')')d--;}while(d);}
 k=peek(p,n).k;return k=='='||k=='{';
}
static void attach(Node *v,Attr *a){if(a){Attr *z=a;while(z->next)z=z->next;z->next=v->attrs;v->attrs=a;}}
static Node *value(P *p){
 Node *v=(Node*)alloca_k(p->c,sizeof(*v));Tok t;v->attrs=is(p,'(')?attrs(p):NULL;t=take(p);v->t=t;
 if(t.k=='{'){v->kind=OBJ;enter(p);v->stmts=statements(p,'}',0);need(p,'}');p->depth--;}
 else if(t.k=='['){
  Elem **tail=&v->items;v->kind=ARR;enter(p);lines(p);
  while(!is(p,']')){Elem *e=(Elem*)alloca_k(p->c,sizeof(*e));
   if(is(p,SPREAD)){Tok z=take(p);e->v=(Node*)alloca_k(p->c,sizeof(Node));e->v->kind=SPREAD_NODE;e->v->t=z;e->v->ref=reference(p,z);}
   else if(named(p)){Attr *a;e->named=1;e->name=name(p);a=is(p,'(')?attrs(p):NULL;accept(p,'=');e->v=value(p);attach(e->v,a);}
   else e->v=value(p);
   *tail=e;tail=&e->next;if(!is(p,']'))boundary(p,2);
  }take(p);p->depth--;
 }else if(t.k=='$'){v->kind=REF;v->ref=reference(p,t);}
 else if(t.k==STRING||t.k==MULTI||t.k==NUMBER||(t.k==ID&&(eq(t.text,"true")||eq(t.text,"false")||eq(t.text,"null")))){v->kind=SCALAR;v->text=t.text;}
 else {p->i--;bad(p,"expected value");}
 return v;
}
static int selective(P *p){
 size_t n=1,d=0;if(peek(p,n).k!='{')return 0;
 do{int k=peek(p,n++).k;if(k==END)return 0;if(k=='{')d++;if(k=='}')d--;}while(d);
 return word(p,"from",n);
}
static Stmt *statements(P *p,int end,int root){
 Stmt *head=NULL,**tail=&head;int content=0;lines(p);
 while(!is(p,end)){
  Stmt *s=(Stmt*)alloca_k(p->c,sizeof(*s));Tok t=peek(p,0);int pub=0;
  if(word(p,"pub",0)&&root&&(word(p,"define",1)||word(p,"import",1))){take(p);pub=1;if(word(p,"import",0)&&!selective(p))bad(p,"only selective imports may be exported");}
  t=peek(p,0);s->t=t;s->pub=pub;
  if(t.k==END)bad(p,"unexpected end");
  if(word(p,"define",0)&&peek(p,1).k==ID){
   take(p);s->kind=DEFINE;s->name.local=take(p).text;if(!accept(p,'=')&&!is(p,'{'))bad(p,"expected definition value");s->v=value(p);
  }else if(word(p,"namespace",0)&&peek(p,1).k==ID){
   Tok uri;take(p);s->kind=NAMESPACE;s->name.local=take(p).text;need(p,'=');uri=take(p);if(uri.k!=STRING)bad(p,"expected URI");s->path=uri.text;
  }else if(word(p,"import",0)&&(peek(p,1).k==STRING||selective(p))){
   Tok path;take(p);s->kind=IMPORT;
   if(accept(p,'{')){size_t cap=4;s->names=(Str*)alloca_k(p->c,cap*sizeof(Str));
    do{Tok n=take(p);if(n.k!=ID)bad(p,"expected imported name");
     if(s->nn==cap){Str *z;cap*=2;z=(Str*)alloca_k(p->c,cap*sizeof(Str));memcpy(z,s->names,s->nn*sizeof(Str));s->names=z;}s->names[s->nn++]=n.text;
    }while(accept(p,','));need(p,'}');if(!word(p,"from",0))bad(p,"expected from");take(p);
   }
   path=take(p);if(path.k!=STRING)bad(p,"expected import path");s->path=path.text;
   if(!s->nn){if(!word(p,"as",0))bad(p,"expected as");take(p);if(!is(p,ID))bad(p,"expected alias");s->alias=take(p).text;}
  }else if(root&&word(p,"schema",0)&&(peek(p,1).k=='{'||peek(p,1).k==STRING)){
   take(p);s->kind=SCHEMA;if(is(p,STRING))s->path=take(p).text;else s->v=value(p);
  }else if(accept(p,SPREAD)){s->kind=SPREAD_ST;s->ref=reference(p,t);content=1;}
  else if(!root&&accept(p,'@')){Attr *a;s->kind=ATTR;s->name=name(p);a=is(p,'(')?attrs(p):NULL;need(p,'=');s->v=value(p);attach(s->v,a);}
  else if(word(p,"override",0)&&(peek(p,1).k==ID||peek(p,1).k==STRING)){
   take(p);s->kind=OVERRIDE;s->name=name(p);need(p,'=');s->v=value(p);content=1;
  }else if(replacement(p)){
   s->kind=OVERRIDE;s->name=name(p);need(p,ASSIGN);s->v=value(p);content=1;
  }else if(named(p)){
   Attr *a;s->name=name(p);a=is(p,'(')?attrs(p):NULL;s->kind=PROP;
   accept(p,'=');s->v=value(p);attach(s->v,a);content=1;
  }else if(root&&!content){s->kind=ROOT;s->v=value(p);}
  else bad(p,"expected declaration");
  *tail=s;tail=&s->next;
  if(s->kind==ROOT){lines(p);if(!is(p,end))bad(p,"unexpected root content");break;}
  if(!is(p,end))boundary(p,root);
 }return head;
}
Stmt *parse_k(Ctx *c,Tokens ts){
 P p={0};size_t j;p.c=c;p.t=(Tok*)alloca_k(c,ts.n*sizeof(Tok));
 for(j=0;j<ts.n;j++)if(ts.v[j].k!=COMMENT)p.t[p.n++]=ts.v[j];
 return statements(&p,END,1);
}
