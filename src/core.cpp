#include "internal.h"
struct Block { Block *next; size_t used,cap; long double align; unsigned char data[1]; };
Str str(const char *s) { return slice(s,strlen(s)); }
Str slice(const char *s,size_t n) { Str a={s,n}; return a; }
int same(Str a,Str b) { return a.n==b.n && (!a.n || !memcmp(a.p,b.p,a.n)); }
int eq(Str a,const char *b) { return same(a,str(b)); }
int cmp(Str a,Str b) { size_t n=a.n<b.n?a.n:b.n; int x=n?memcmp(a.p,b.p,n):0; return x?x:(a.n>b.n)-(a.n<b.n); }
void fail_k(Ctx *c,const char *code,const char *phase,const char *message,size_t a,size_t b) {
 c->code=code;c->phase=phase;c->message=message;c->start=a;c->end=b;throw KivoFailure{};
}
void *alloca_k(Ctx *c,size_t n) {
 size_t align=sizeof(long double)>sizeof(void*)?sizeof(long double):sizeof(void*);
 Block *b=c->blocks; size_t cap;
 if(n>SIZE_MAX-align || n>128u*1024u*1024u) fail_k(c,"RESOURCE","resolve","allocation limit",0,0);
 n=(n+align-1)/align*align; if(!n)n=align;
 if(!b || n>b->cap-b->used) {
  cap=n>65536?n:65536;
  b=(Block*)malloc(sizeof(Block)+cap);
  if(!b)fail_k(c,"RESOURCE","resolve","allocation failed",0,0);
  b->next=c->blocks;b->used=0;b->cap=cap;c->blocks=b;
 }
 { void *p=b->data+b->used;b->used+=n;memset(p,0,n);return p; }
}
Str copy_k(Ctx *c,const char *s,size_t n) { char *p=(char*)alloca_k(c,n+1); if(n)memcpy(p,s,n);p[n]=0;return slice(p,n); }
void clear_k(Ctx *c) { size_t i;Block *b=c->blocks;for(i=0;i<c->ndocs;i++)yyjson_doc_free(c->docs[i]);
 while(b){Block *next=b->next;free(b);b=next;}c->blocks=NULL; }
void putn(Buf *b,const char *p,size_t n) {
 size_t cap;char *q;
 if(n>b->c->expansion || b->n>b->c->expansion-n)fail_k(b->c,"RESOURCE","format","output budget exceeded",0,0);
 if(b->n+n+1>b->cap) {
  cap=b->cap?b->cap:128;while(cap<b->n+n+1)cap*=2;
  q=(char*)alloca_k(b->c,cap);if(b->n)memcpy(q,b->p,b->n);b->p=q;b->cap=cap;
 }
 if(n)memcpy(b->p+b->n,p,n);b->n+=n;b->p[b->n]=0;
}
void puts_k(Buf *b,const char *s){putn(b,s,strlen(s));}
void puts_s(Buf *b,Str s){putn(b,s.p,s.n);}
void quote_k(Buf *b,Str s,int json) {
 static const char hex[]="0123456789abcdef";size_t i;puts_k(b,"\"");
 for(i=0;i<s.n;i++){unsigned char x=(unsigned char)s.p[i];const char *esc=NULL;
  switch(x){case '"':esc="\\\"";break;case '\\':esc="\\\\";break;case '\n':esc="\\n";break;case '\r':esc="\\r";break;case '\t':esc="\\t";break;case '\b':esc="\\b";break;case '\f':esc="\\f";break;}
  if(esc)puts_k(b,esc);else if(x<32){char h[6]={'\\','u','0','0',hex[x>>4],hex[x&15]};putn(b,h,6);}else putn(b,s.p+i,1);
 }puts_k(b,"\"");(void)json;
}
void indent_k(Buf *b,int d){while(d-->0)puts_k(b,"    ");}
int utf_k(const char *s,size_t n,size_t *i) {
 unsigned char x;int cp,k,j,min;if(*i>=n)return -1;x=(unsigned char)s[(*i)++];
 if(x<128)return x;
 if(x>=0xc2&&x<=0xdf){cp=x&31;k=1;min=128;}
 else if(x>=0xe0&&x<=0xef){cp=x&15;k=2;min=2048;}
 else if(x>=0xf0&&x<=0xf4){cp=x&7;k=3;min=65536;}else return -1;
 for(j=0;j<k;j++){if(*i>=n || ((unsigned char)s[*i]&0xc0)!=0x80)return -1;cp=(cp<<6)|((unsigned char)s[(*i)++]&63);}
 if(cp<min||cp>0x10ffff||(cp>=0xd800&&cp<=0xdfff))return -1;return cp;
}
int name_eq(Name a,Name b){return same(a.uri,b.uri)&&same(a.local,b.local);}
int integer_k(Str s){
 size_t i=0,fraction=0;int dot=0,exponent=0,negative=0;
 if(i<s.n&&(s.p[i]=='-'||s.p[i]=='+'))i++;
 if(i+1<s.n&&s.p[i]=='0'&&(s.p[i+1]=='x'||s.p[i+1]=='X'))return 1;
 for(;i<s.n&&s.p[i]!='e'&&s.p[i]!='E';i++){
  if(s.p[i]=='.')dot=1;else if(dot)fraction++;
 }
 if(i<s.n){i++;if(i<s.n&&(s.p[i]=='-'||s.p[i]=='+')){negative=s.p[i]=='-';i++;}
  for(;i<s.n&&exponent<100000;i++)exponent=exponent*10+s.p[i]-'0';
  if(negative)exponent=-exponent;}
 return exponent>=(int)fraction;
}
