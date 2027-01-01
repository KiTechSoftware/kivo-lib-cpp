#ifndef KIVO_INTERNAL_H
#define KIVO_INTERNAL_H
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <ctype.h>
#include <limits.h>
#include "yyjson.h"

typedef struct { const char *p; size_t n; } Str;
typedef struct Block Block;
typedef struct Violation {const char *path,*key; struct Violation *next;} Violation;
struct KivoFailure {};
typedef struct { Block *blocks; const char *code,*phase,*message; size_t start,end;
  size_t source_limit,nesting,tokens,visits,expansion,digits,exponent,comments,work;
  size_t count,charged,aggregate_bytes,aggregate_tokens,import_docs,import_depth,pattern_length,pattern_repeat,applications;
  size_t used_bytes,used_tokens,used_docs,expanded,pattern_used;
  yyjson_doc **docs; size_t ndocs,cdocs;
  Violation *issues; size_t nissues;
  struct Val **schemas; Str *schema_paths; size_t ns,cs; const char *constraint; const char *path; } Ctx;
Str str(const char *s);
Str slice(const char *s,size_t n);
int same(Str a,Str b);
int eq(Str a,const char *b);
int cmp(Str a,Str b);
void *alloca_k(Ctx *c,size_t n);
Str copy_k(Ctx *c,const char *s,size_t n);
void fail_k(Ctx *c,const char *code,const char *phase,const char *message,size_t a,size_t b);
void clear_k(Ctx *c);
typedef struct { Ctx *c; char *p; size_t n,cap; } Buf;
void putn(Buf *b,const char *p,size_t n);
void puts_k(Buf *b,const char *s);
void puts_s(Buf *b,Str s);
void quote_k(Buf *b,Str s,int json);
void indent_k(Buf *b,int d);
int utf_k(const char *s,size_t n,size_t *i);
int id_start(int cp);
int id_more(int cp);
int valid_name(Str s);

enum { END=256, NL, COMMENT, ID, STRING, MULTI, NUMBER, ASSIGN, SPREAD };
typedef struct { int k; Str raw,text; size_t a,b; } Tok;
typedef struct { Tok *v; size_t n; Str source; } Tokens;
Tokens lex_k(Ctx *c,Str source);
Str number_k(Ctx *c,Str raw);
int integer_k(Str number);

typedef struct { Str uri,local; } Name;
typedef struct { Name name; struct Val *v; } Entry;
typedef struct Val { const char *kind; Str text; Entry *props,*attrs; size_t np,na;
 struct Item *items; size_t ni,cp,ca,ci; Entry *bindings; size_t nb; } Val;
typedef struct Item { Name name; int named; Val *v; } Item;
typedef struct Node Node;
typedef struct Stmt Stmt;
typedef struct Attr Attr;
typedef struct Ref Ref;
struct Attr { Name name; Node *v; Attr *next; };
struct Node { int kind; Tok t; Str text; Stmt *stmts; struct Elem *items; Attr *attrs; Ref *ref; };
typedef struct Elem { Name name; int named; Node *v; struct Elem *next; } Elem;
typedef struct Step { int kind; Name name; size_t index; struct Step *next; } Step;
struct Ref { Str alias,name; Step *steps; };
struct Stmt { int kind,pub; Tok t; Name name; Node *v; Ref *ref; Str path,alias; Str *names; size_t nn; Stmt *next; };
enum { OBJ=1, ARR, SCALAR, REF, SPREAD_NODE };
enum { PROP=1, ATTR, OVERRIDE, DEFINE, NAMESPACE, IMPORT, SCHEMA, SPREAD_ST, ROOT };
Stmt *parse_k(Ctx *c,Tokens ts);
Val *resolve_k(Ctx *c,Stmt *st,yyjson_val *request);
void envelope_k(Ctx *c,Buf *b,Val *v);
void canonical_k(Ctx *c,Buf *b,Val *v);
void format_k(Ctx *c,Buf *b,Tokens ts,const char *mode);
int name_eq(Name a,Name b);
void check_schema_k(Ctx *c,Val *schema,int child,size_t depth);
void pattern_check_k(Ctx *c,Str pattern);
int pattern_search_k(Ctx *c,Str pattern,Str text);
void json_validate_k(Ctx *c,Val *v,yyjson_val *schema);
void validate_native_k(Ctx *c,Val *v,Val *schema);
void schemas_k(Ctx *c,Val *v,yyjson_val *request,int check);
#endif
