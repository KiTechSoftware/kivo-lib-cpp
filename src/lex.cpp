#include "internal.h"
#include "xid.h"
static int in_range(int x,const int a[][2],size_t n) {
 size_t l=0,h=n;while(l<h){size_t m=l+(h-l)/2;if(a[m][1]<x)l=m+1;else h=m;}
 return l<n && a[l][0]<=x;
}
int id_start(int cp){return cp=='_'||in_range(cp,XID_Start,sizeof(XID_Start)/sizeof(*XID_Start));}
int id_more(int cp){return cp=='-'||cp=='_'||in_range(cp,XID_Continue,sizeof(XID_Continue)/sizeof(*XID_Continue));}
int valid_name(Str s){size_t i=0;int cp;if(!s.n || !id_start(utf_k(s.p,s.n,&i)))return 0;
 while(i<s.n){cp=utf_k(s.p,s.n,&i);if(!id_more(cp))return 0;}return 1;}
static int digit(int x){if(x>='0'&&x<='9')return x-'0';if(x>='a'&&x<='f')return x-'a'+10;if(x>='A'&&x<='F')return x-'A'+10;return -1;}
static void cp_put(Buf *b,int cp) {
 char t[4];size_t n=0;
 if(cp<128)t[n++]=(char)cp;
 else if(cp<2048){t[n++]=(char)(0xc0|(cp>>6));t[n++]=(char)(0x80|(cp&63));}
 else if(cp<65536){t[n++]=(char)(0xe0|(cp>>12));t[n++]=(char)(0x80|((cp>>6)&63));t[n++]=(char)(0x80|(cp&63));}
 else {t[n++]=(char)(0xf0|(cp>>18));t[n++]=(char)(0x80|((cp>>12)&63));t[n++]=(char)(0x80|((cp>>6)&63));t[n++]=(char)(0x80|(cp&63));}putn(b,t,n);
}
static int hex4(Ctx *c,Str s,size_t *i,size_t a){int j,v=0,d;for(j=0;j<4;j++){
 if(*i>=s.n||(d=digit((unsigned char)s.p[(*i)++]))<0)fail_k(c,"SYNTAX","lex","invalid Unicode escape",a,*i);
 v=v*16+d;}return v;}
static int num_scan(Ctx *c,Str s,size_t a) {
 size_t i=0,n=0;int base=10,d,prev=0,exp=0;
 if(i<s.n&&(s.p[i]=='+'||s.p[i]=='-'))i++;
 if(i+1<s.n&&s.p[i]=='0'){
  int x=tolower((unsigned char)s.p[i+1]);base=x=='x'?16:x=='b'?2:x=='o'?8:10;
  if(base!=10)i+=2;
 }
 if(base!=10){
  while(i<s.n){d=digit((unsigned char)s.p[i++]);if(d>=0&&d<base){n++;prev=1;}
   else if(s.p[i-1]=='_'&&prev){prev=0;}else return 0;}
  if(!prev)return 0;
 } else {
  size_t begin=i;
  if(i>=s.n||!isdigit((unsigned char)s.p[i]))return 0;
  if(s.p[i]=='0'){i++;n++;}
  else {while(i<s.n&&(isdigit((unsigned char)s.p[i])||s.p[i]=='_')){
   int x=s.p[i++];if(x=='_'){if(!prev)return 0;prev=0;}else {prev=1;n++;}}
   if(!prev)return 0;}
  (void)begin;
  if(i<s.n&&s.p[i]=='.'){i++;prev=0;
   while(i<s.n&&(isdigit((unsigned char)s.p[i])||s.p[i]=='_')){
    int x=s.p[i++];if(x=='_'){if(!prev)return 0;prev=0;}else{prev=1;n++;}}
   if(!prev)return 0;}
  if(i<s.n&&(s.p[i]=='e'||s.p[i]=='E')){i++;prev=0;if(i<s.n&&(s.p[i]=='+'||s.p[i]=='-'))i++;
   while(i<s.n&&(isdigit((unsigned char)s.p[i])||s.p[i]=='_')){
    int x=s.p[i++];if(x=='_'){if(!prev)return 0;prev=0;}else{prev=1;if(exp<100000)exp=exp*10+x-'0';}}
   if(!prev)return 0;
  }
  if(i!=s.n)return 0;
 }
 if(n>c->digits||exp>(int)c->exponent)fail_k(c,"RESOURCE","lex","numeric limit exceeded",a,a+s.n);
 return 1;
}
static int plain_count(int n,int p){return p>=0?n+p:n+p>0?n:1-p;}
static void plain_out(Buf *b,const char *digits,size_t n,int p){
 size_t i;if(p>=0){putn(b,digits,n);for(i=0;i<(size_t)p;i++)puts_k(b,"0");}
 else if((int)n+p>0){size_t k=(size_t)((int)n+p);putn(b,digits,k);puts_k(b,".");putn(b,digits+k,n-k);}
 else{puts_k(b,"0.");for(i=0;i<(size_t)(-p-(int)n);i++)puts_k(b,"0");putn(b,digits,n);}
}
Str number_k(Ctx *c,Str raw) {
 size_t i=0,n=0,j,frac=0;int neg=0,power=0,base=10,ex=0,exneg=0;
 char *digits=(char*)alloca_k(c,raw.n*2+32);Buf b={c,0,0,0};
 if(raw.p[i]=='+'||raw.p[i]=='-'){neg=raw.p[i]=='-';i++;}
 if(i+1<raw.n&&raw.p[i]=='0'){int x=tolower((unsigned char)raw.p[i+1]);base=x=='x'?16:x=='o'?8:x=='b'?2:10;}
 if(base!=10){
  /* little endian decimal digits */
  i+=2;digits[n++]=0;
  for(;i<raw.n;i++){int d=digit((unsigned char)raw.p[i]),carry=d;if(d<0)continue;
   for(j=0;j<n;j++){int x=digits[j]*base+carry;digits[j]=(char)(x%10);carry=x/10;}
   while(carry){digits[n++]=(char)(carry%10);carry/=10;}
  }
  for(j=0;j<n/2;j++){char t=digits[j];digits[j]=digits[n-1-j];digits[n-1-j]=t;}
  for(j=0;j<n;j++)digits[j]+='0';
 }else{
  int dot=0;
  for(;i<raw.n;i++){int x=raw.p[i];if(x=='_')continue;if(x=='.'){dot=1;continue;}
   if(x=='e'||x=='E'){i++;break;}digits[n++]=(char)x;if(dot)frac++;}
  if(i<raw.n){if(raw.p[i]=='+'||raw.p[i]=='-'){exneg=raw.p[i]=='-';i++;}
   for(;i<raw.n;i++)if(raw.p[i]!='_')ex=ex*10+raw.p[i]-'0';}
  power=(exneg?-ex:ex)-(int)frac;
 }
 j=0;while(j<n&&digits[j]=='0')j++;if(j==n)return str("0");
 while(n>j&&digits[n-1]=='0'){n--;power++;}
 digits+=j;n-=j;if(neg)puts_k(&b,"-");
 if(plain_count((int)n,power)<=4096)plain_out(&b,digits,n,power);
 else{
  static const int ranges[][2]={{-10000,-10000},{-9999,-1000},{-999,-100},{-99,-10},{-9,-1},{0,0},{1,9},{10,99},{100,999},{1000,9999},{10000,10000}};
  int best=0,cost=INT_MAX,found=0,targets[3]={power,power+(int)n-1,0};size_t r,t;
  for(r=0;r<sizeof(ranges)/sizeof(*ranges);r++)for(t=0;t<3;t++){
   int e=targets[t],d=1,z,score;if(e<ranges[r][0])e=ranges[r][0];if(e>ranges[r][1])e=ranges[r][1];
   z=abs(e);while(z>=10){d++;z/=10;}score=plain_count((int)n,power-e)+d;
   if(score<=4096&&(!found||score<cost||(score==cost&&(abs(e)<abs(best)||(abs(e)==abs(best)&&e<best))))){found=1;cost=score;best=e;}
  }
  if(found){char e[32];plain_out(&b,digits,n,power-best);sprintf(e,"e%d",best);puts_k(&b,e);}
  else if(power>=0){
   size_t len=n+(size_t)power,k=0,start=0;char *dec=(char*)alloca_k(c,len+1),*hex=(char*)alloca_k(c,len+1);
   memcpy(dec,digits,n);memset(dec+n,'0',(size_t)power);
   while(start<len){int rem=0;size_t q;for(q=start;q<len;q++){int x=rem*10+dec[q]-'0';dec[q]=(char)('0'+x/16);rem=x%16;}
    hex[k++]="0123456789abcdef"[rem];while(start<len&&dec[start]=='0')start++;}
   if(k>4096)fail_k(c,"RESOURCE","lex","number outside canonical profile",0,0);
   puts_k(&b,"0x");while(k)putn(&b,hex+--k,1);
  }else fail_k(c,"RESOURCE","lex","number outside canonical profile",0,0);
 }
 return slice(b.p,b.n);
}
static int starts(Str s,size_t i,const char *p){size_t n=strlen(p);return i<=s.n&&n<=s.n-i&&!memcmp(s.p+i,p,n);}
Tokens lex_k(Ctx *c,Str s) {
 Tokens out={0};size_t i=0,cap=0,count=0,check=0;int cp;
 out.source=s;
 if(s.n>c->source_limit)fail_k(c,"RESOURCE","lex","source limit exceeded",0,0);
 if(s.n>c->aggregate_bytes-c->used_bytes)fail_k(c,"RESOURCE","resolve","aggregate source budget exceeded",0,0);
 c->used_bytes+=s.n;
 while(check<s.n){size_t a=check;if(utf_k(s.p,s.n,&check)<0)fail_k(c,"SYNTAX","lex","invalid UTF-8",a,check);}
 if(starts(s,0,"\xef\xbb\xbf"))i=3;
 while(i<s.n){
  size_t a=i;int k=0;Str val={0};unsigned char x=(unsigned char)s.p[i];
  if(x==' '||x=='\t'){i++;continue;}
  if(x=='\n'||starts(s,i,"\r\n")){i+=x=='\r'?2:1;k=NL;}
  else if(x=='#'||starts(s,i,"//")){while(i<s.n&&s.p[i]!='\n'&&s.p[i]!='\r')i++;k=COMMENT;}
  else if(starts(s,i,"/*")){size_t d=1;i+=2;while(i<s.n&&d){
   if(starts(s,i,"/*")){i+=2;if(++d>c->comments)fail_k(c,"RESOURCE","lex","comment depth exceeded",a,i);}
   else if(starts(s,i,"*/")){i+=2;d--;}else i++;}
   if(d)fail_k(c,"SYNTAX","lex","unclosed comment",a,i);k=COMMENT;
  } else if(x=='"'||x=='\''){
   Buf b={c,0,0,0};int multi=i+2<s.n&&s.p[i+1]==x&&s.p[i+2]==x;size_t q=multi?3:1;
   i+=q;while(i<s.n && !(i+q<=s.n&&!memcmp(s.p+i,s.p+a,q))){
    unsigned char ch=(unsigned char)s.p[i++];
    if(!multi&&ch<32)fail_k(c,"SYNTAX","lex","control in string",i-1,i);
    if(x=='"'&&ch=='\\'){
     int e,cp2;if(i>=s.n)fail_k(c,"SYNTAX","lex","unclosed string",a,i);e=s.p[i++];
     switch(e){case '"':case '\\':case '/':ch=(unsigned char)e;break;
      case 'b':ch='\b';break;case 'f':ch='\f';break;case 'n':ch='\n';break;case 'r':ch='\r';break;case 't':ch='\t';break;
      case 'u': cp2=hex4(c,s,&i,a);
       if(cp2>=0xd800&&cp2<=0xdbff){int lo;if(!starts(s,i,"\\u"))fail_k(c,"SYNTAX","lex","unpaired surrogate",a,i);
        i+=2;lo=hex4(c,s,&i,a);if(lo<0xdc00||lo>0xdfff)fail_k(c,"SYNTAX","lex","unpaired surrogate",a,i);
        cp2=0x10000+((cp2-0xd800)<<10)+lo-0xdc00;}
       else if(cp2>=0xdc00&&cp2<=0xdfff)fail_k(c,"SYNTAX","lex","unpaired surrogate",a,i);
       cp_put(&b,cp2);continue;
      default:fail_k(c,"SYNTAX","lex","invalid escape",i-2,i);
     }
    }putn(&b,(const char*)&ch,1);
   }
   if(i+q>s.n)fail_k(c,"SYNTAX","lex","unclosed string",a,i);
   i+=q;k=multi?MULTI:STRING;val=slice(b.p?b.p:"",b.n);
  } else if(starts(s,i,":=")){i+=2;k=ASSIGN;}
  else if(starts(s,i,"...")){i+=3;k=SPREAD;}
  else if(strchr("{}[]()=,;@$:.",x)&&x){i++;k=x;}
  else {
   size_t t=i;cp=utf_k(s.p,s.n,&t);
   if(id_start(cp)){i=t;while(i<s.n){t=i;cp=utf_k(s.p,s.n,&t);if(!id_more(cp))break;i=t;}k=ID;}
   else if((x>='0'&&x<='9')||x=='+'||x=='-'){
    i++;while(i<s.n&&(isalnum((unsigned char)s.p[i])||strchr("_.+-",s.p[i])&&s.p[i]))i++;
    if(!num_scan(c,slice(s.p+a,i-a),a))fail_k(c,"SYNTAX","lex","invalid number",a,i);
    k=NUMBER;
   } else fail_k(c,"SYNTAX","lex","unexpected character",a,t);
  }
  if(k!=NL&&k!=COMMENT&&++count>c->tokens)fail_k(c,"RESOURCE","lex","token limit exceeded",a,i);
  if(out.n==cap){Tok *p;cap=cap?cap*2:128;p=(Tok*)alloca_k(c,cap*sizeof(Tok));if(out.n)memcpy(p,out.v,out.n*sizeof(Tok));out.v=p;}
  out.v[out.n].k=k;out.v[out.n].a=a;out.v[out.n].b=i;out.v[out.n].raw=slice(s.p+a,i-a);
  out.v[out.n].text=val.p?val:out.v[out.n].raw;out.n++;
 }
 {Tok *p=(Tok*)alloca_k(c,(out.n+1)*sizeof(Tok));if(out.n)memcpy(p,out.v,out.n*sizeof(Tok));out.v=p;
 p[out.n].k=END;p[out.n].a=p[out.n].b=s.n;p[out.n].raw=p[out.n].text=str("");out.n++;}
 if(count>c->aggregate_tokens-c->used_tokens)fail_k(c,"RESOURCE","resolve","aggregate token budget exceeded",0,0);
 c->used_tokens+=count;return out;
}
