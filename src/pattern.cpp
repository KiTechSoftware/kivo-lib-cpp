#include "internal.h"
typedef struct Range {int a,b;struct Range *next;} Range;
typedef struct N N;
struct N {int kind,cp,neg,lo,hi;Range *ranges;N *first,*last,*next,*prev;};
typedef struct {Ctx *c;int *s;size_t n,i;} P;
enum {LIT=1,ANY,START,STOP,CLASS,SEQ,ALT,REP};
static void bad(P *p){fail_k(p->c,"SCHEMA","schema","invalid portable pattern",0,0);}
static int peek(P *p){return p->i<p->n?p->s[p->i]:-1;}
static int take(P *p){if(p->i>=p->n)bad(p);return p->s[p->i++];}
static N *node(P *p,int k){N *n=(N*)alloca_k(p->c,sizeof(*n));n->kind=k;return n;}
static void append(N *parent,N *n){if(parent->last){parent->last->next=n;n->prev=parent->last;}else parent->first=n;parent->last=n;}
static int meta(int x){return x>=0&&x<128&&strchr("\\.[](){}?*+|^$-",x)!=NULL;}
static int literal(P *p){int x=take(p);if(x=='\\'){x=take(p);if(!meta(x))bad(p);}return x;}
static int integer(P *p){int v=0,x=peek(p),seen=0;while(x>='0'&&x<='9'){seen=1;v=v*10+take(p)-'0';
 if((size_t)v>p->c->pattern_repeat)fail_k(p->c,"RESOURCE","schema","pattern repetition exceeded",0,0);x=peek(p);}if(!seen)bad(p);return v;}
static N *expression(P *p,size_t depth){
 N *alt=node(p,ALT),*seq;
 if(depth>p->c->nesting)fail_k(p->c,"RESOURCE","schema","pattern nesting exceeded",0,0);
 for(;;){seq=node(p,SEQ);
  while(peek(p)>=0&&peek(p)!=')'&&peek(p)!='|'){
   int x=peek(p),q;N *a;
   if(x=='('){take(p);a=expression(p,depth+1);if(take(p)!=')')bad(p);}
   else if(x=='['){Range **tail;take(p);a=node(p,CLASS);if(peek(p)=='^'){take(p);a->neg=1;}tail=&a->ranges;
    while(peek(p)>=0&&peek(p)!=']'){Range *r;if(peek(p)=='-')bad(p);r=(Range*)alloca_k(p->c,sizeof(*r));r->a=r->b=literal(p);
     if(peek(p)=='-'){take(p);if(peek(p)<0||peek(p)==']'||peek(p)=='-')bad(p);r->b=literal(p);if(r->b<r->a)bad(p);}
     *tail=r;tail=&r->next;}
    if(!a->ranges||take(p)!=']')bad(p);
   }else if(x=='.'||x=='^'||x=='$'){take(p);a=node(p,x=='.'?ANY:x=='^'?START:STOP);}
   else{if(x!='\\'&&meta(x))bad(p);a=node(p,LIT);a->cp=literal(p);}
   q=peek(p);if(q=='?'||q=='*'||q=='+'||q=='{'){
    N *rep;if(a->kind==START||a->kind==STOP)bad(p);take(p);rep=node(p,REP);rep->first=a;
    rep->lo=q=='+'?1:0;rep->hi=q=='?'?1:-1;
    if(q=='{'){rep->lo=integer(p);rep->hi=rep->lo;if(peek(p)==','){take(p);rep->hi=peek(p)=='}'?-1:integer(p);}
     if(take(p)!='}'||(rep->hi>=0&&rep->hi<rep->lo))bad(p);}
    a=rep;
   }append(seq,a);
  }
  if(!seq->first)bad(p);append(alt,seq);if(peek(p)!='|')break;take(p);
 }return alt;
}
typedef struct {int kind,cp,neg,a,b;Range *ranges;} State;
typedef struct {Ctx *c;State *s;int n;} Code;
static int emit(Code *c,int kind,int a,int b,N *n){
 State *s;if(c->n>=8192)fail_k(c->c,"RESOURCE","schema","pattern state limit",0,0);
 s=&c->s[c->n];s->kind=kind;s->a=a;s->b=b;if(n){s->cp=n->cp;s->neg=n->neg;s->ranges=n->ranges;}return c->n++;
}
static int compile(Code *c,N *n,int end){
 N *x;int a,b,i;
 if(n->kind==SEQ){for(x=n->last;x;x=x->prev)end=compile(c,x,end);return end;}
 if(n->kind==ALT){x=n->last;end=compile(c,x,end);for(x=x->prev;x;x=x->prev){a=compile(c,x,/* shared continuation below */0);
   /* Alternatives are compiled by the caller's continuation. */
   (void)a;} }
 return end;
}
static int build(Code *c,N *n,int end){
 N *x;int a,b,i,tail;
 if(n->kind==SEQ){for(x=n->last;x;x=x->prev)end=build(c,x,end);return end;}
 if(n->kind==ALT){tail=end;x=n->last;a=build(c,x,tail);
  for(x=x->prev;x;x=x->prev){b=build(c,x,tail);a=emit(c,9,b,a,NULL);}return a;}
 if(n->kind==REP){
  if(n->hi<0){a=emit(c,9,0,end,NULL);b=build(c,n->first,a);c->s[a].a=b;end=a;}
  else for(i=n->lo;i<n->hi;i++){a=build(c,n->first,end);end=emit(c,9,a,end,NULL);}
  for(i=0;i<n->lo;i++)end=build(c,n->first,end);return end;
 }return emit(c,n->kind,end,0,n);
}
static N *parse(Ctx *c,Str s){
 P p={0};size_t i=0;int cp;p.c=c;p.s=(int*)alloca_k(c,(s.n+1)*sizeof(int));
 while(i<s.n){cp=utf_k(s.p,s.n,&i);if(cp<0)bad(&p);p.s[p.n++]=cp;}
 if(p.n>c->pattern_length)fail_k(c,"RESOURCE","schema","pattern length exceeded",0,0);
 if(!p.n)return NULL;
 {N *n=expression(&p,0);if(p.i!=p.n)bad(&p);return n;}
}
void pattern_check_k(Ctx *c,Str s){(void)parse(c,s);}
static void closure(Code *c,int start,size_t pos,size_t len,int *seen,int generation,int *list,int *count,int *stack){
 int sp=0;stack[sp++]=start;
 while(sp){int i=stack[--sp];State *s;if(seen[i]==generation)continue;seen[i]=generation;s=&c->s[i];
  if(s->kind==9){stack[sp++]=s->a;stack[sp++]=s->b;}
  else if(s->kind==START||s->kind==STOP){if((s->kind==START&&pos==0)||(s->kind==STOP&&pos==len))stack[sp++]=s->a;}
  else list[(*count)++]=i;
 }
}
int pattern_search_k(Ctx *c,Str pat,Str text){
 N *root=parse(c,pat);Code code={c,0,0};int start,*seen,*stack,*active,*next,*cps,g=1,n=0;
 size_t i=0,len=0,pl=0,pos;int cp;
 while(i<pat.n){utf_k(pat.p,pat.n,&i);pl++;}i=0;
 cps=(int*)alloca_k(c,(text.n+1)*sizeof(int));while(i<text.n)cps[len++]=utf_k(text.p,text.n,&i);
 if(pl+1>(c->work-c->pattern_used)/(len+1))fail_k(c,"RESOURCE","schema","pattern work exceeded",0,0);
 c->pattern_used+=(pl+1)*(len+1);
 if(!root)return 1;
 code.s=(State*)alloca_k(c,8192*sizeof(State));emit(&code,0,0,0,NULL);start=build(&code,root,0);
 seen=(int*)alloca_k(c,8192*sizeof(int));stack=(int*)alloca_k(c,16384*sizeof(int));
 active=(int*)alloca_k(c,8192*sizeof(int));next=(int*)alloca_k(c,8192*sizeof(int));
 for(pos=0;pos<=len;pos++){
  int j,nn=0;closure(&code,start,pos,len,seen,g,active,&n,stack);
  for(j=0;j<n;j++)if(active[j]==0)return 1;
  if(pos==len)break;cp=cps[pos];g++;
  for(j=0;j<n;j++){State *s=&code.s[active[j]];int ok=s->kind==LIT?cp==s->cp:s->kind==ANY?cp!='\n':0;
   if(s->kind==CLASS){Range *r;ok=0;for(r=s->ranges;r;r=r->next)if(cp>=r->a&&cp<=r->b){ok=1;break;}if(s->neg)ok=!ok;}
   if(ok)closure(&code,s->a,pos+1,len,seen,g,next,&nn,stack);
  }
  {int *tmp=active;active=next;next=tmp;n=nn;}
 }
 return 0;
}
