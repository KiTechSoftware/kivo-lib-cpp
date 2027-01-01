#include "internal.h"
static int op(int k){return k=='{'||k=='['||k=='(';}
static int cl(int k){return k=='}'||k==']'||k==')';}
static int linecomment(Tok t){return t.k==COMMENT&&t.raw.n&&(t.raw.p[0]=='#'||(t.raw.n>1&&t.raw.p[1]=='/'));}
static size_t lower(Tokens ts,size_t offset){
 size_t l=0,h=ts.n;while(l<h){size_t m=l+(h-l)/2;if(ts.v[m].a<offset)l=m+1;else h=m;}return l;
}
static void nl(Buf *b,int d){puts_k(b,"\n");indent_k(b,d);}
static void comments(Buf *b,Tokens ts,size_t a,size_t z,Str source,int depth,int force,const char *mode){
 size_t i,cursor=a;int wrote=0;
 for(i=lower(ts,a);i<ts.n&&ts.v[i].a<z;i++){Tok t=ts.v[i];size_t j,lines=0;if(t.k!=COMMENT||t.b>z)continue;
  for(j=cursor;j<t.a;j++)if(source.p[j]=='\n')lines++;
  if(lines){while(lines--)nl(b,depth);}else if(b->n&&(t.a>cursor||strcmp(mode,"compact")))puts_k(b," ");
  puts_s(b,t.raw);cursor=t.b;wrote=1;
 }
 if(wrote){size_t j,lines=0;for(j=cursor;j<z;j++)if(source.p[j]=='\n')lines++;
  if(lines||force){if(!lines)lines=1;while(lines--)nl(b,depth);}else if(z<source.n)puts_k(b," ");}
}
void format_k(Ctx *c,Buf *b,Tokens ts,const char *mode){
 size_t i,j,n=0,sp=0;Tok *sig=(Tok*)alloca_k(c,ts.n*sizeof(Tok));int *multi=(int*)alloca_k(c,ts.n*sizeof(int));
 size_t *indices=(size_t*)alloca_k(c,ts.n*sizeof(size_t)),*hard=(size_t*)alloca_k(c,(ts.n+1)*sizeof(size_t));
 int *selector=(int*)alloca_k(c,ts.n*sizeof(int));size_t *stack=(size_t*)alloca_k(c,ts.n*sizeof(size_t));
 Str source=ts.source;int path=0,standard=!strcmp(mode,"standard"),compact=!strcmp(mode,"compact");
 if(!standard&&!compact&&strcmp(mode,"inline"))fail_k(c,"SYNTAX","format","unknown format mode",0,0);
 for(i=0;i<ts.n;i++){int k=ts.v[i].k;hard[i+1]=hard[i]+(k==MULTI||linecomment(ts.v[i])||(k==COMMENT&&memchr(ts.v[i].raw.p,'\n',ts.v[i].raw.n)));
  if(k!=NL&&k!=COMMENT&&k!=END&&k!=','&&k!=';'){indices[n]=i;sig[n++]=ts.v[i];}}
 for(i=0;i<n;i++){
  int k=sig[i].k;
  if(i&&sig[i-1].b!=sig[i].a)path=0;
  if(k=='$'||k==SPREAD){path=1;continue;}
  if(path){if(k=='[')selector[i]=1;else if(k!=']'&&k!='.'&&k!='@'&&k!=':'&&k!=ID&&k!=STRING&&k!=NUMBER)path=0;}
  if(op(k))stack[sp++]=i;
  else if(cl(k)&&sp){size_t a=stack[--sp];int has_hard=hard[indices[i]]!=hard[indices[a]+1];
   multi[a]=!selector[a]&&(standard||(!compact&&has_hard));
  }
 }
 sp=0;
 if(!n){comments(b,ts,0,source.n,source,0,0,mode);}
 else{
  comments(b,ts,0,sig[0].a,source,0,0,mode);
  for(i=0;i<n;i++){Tok t=sig[i];int k=t.k;
   if(i){Tok p=sig[i-1];int boundary=0,hascomments=0,line=0;
    int depth=(int)sp-(cl(k)&&sp?1:0),m=sp?multi[stack[sp-1]]:0,items=!op(p.k)&&!cl(k);
    for(j=indices[i-1]+1;j<indices[i];j++){
     int g=ts.v[j].k;if(g==NL||g==','||g==';')boundary=1;
     if(g==COMMENT){hascomments=1;if(linecomment(ts.v[j]))line=1;}
    }
    if(hascomments){
     if(boundary&&items){if(sp)puts_k(b,",");else if(compact&&!line)puts_k(b,";");}
     comments(b,ts,p.b,t.a,source,depth,(m&&(op(p.k)||cl(k)||boundary))||(!sp&&boundary&&!compact),mode);
    }else if(cl(k)){if(!op(p.k)&&m)nl(b,depth);}
    else if(op(p.k)){if(m)nl(b,depth);}
    else if(boundary){if(!depth){if(compact)puts_k(b,";");else nl(b,0);}
     else if(m){puts_k(b,",");nl(b,depth);}else{puts_k(b,",");if(!compact)puts_k(b," ");}}
    else{
     int space=1;if(k=='['&&selector[i])space=0;
     else if(k=='='||p.k=='='||k==ASSIGN||p.k==ASSIGN||op(k))space=!compact;
     else if(k==':'||k=='.'||p.k==':'||p.k=='.'||p.k=='@'||p.k=='$'||p.k==SPREAD)space=0;
     if(space)puts_k(b," ");
    }
   }
   if(cl(k)&&sp)sp--;puts_s(b,t.raw);if(op(k))stack[sp++]=i;
  }
  comments(b,ts,sig[n-1].b,source.n,source,0,0,mode);
 }
 if(!b->n||b->p[b->n-1]!='\n')puts_k(b,"\n");(void)c;
}
