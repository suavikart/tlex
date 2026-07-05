# TLex / TParser

A C++17 lexer and parser that has been in production since ~1995 (originally a port of Wirth's Modula lexer). Built for parsing configs, DSLs, and data formats - not for writing compilers.

See `examples.cpp` for complete, compilable examples.

## Design

Three function families, consistent across all token types:

- `is_*` - peek without consuming
- `get_*` - consume if matched, return empty token otherwise
- `expected_*` - consume or throw

Tokens reference the source buffer directly via `TStr` (pointer + length). No allocations except for strings with escape sequences. Internal representation is `char32_t`; input can be UTF-8, ASCII, Win1251, or KOI8-R.

`TLex` is a lightweight value type - copy freely. In `TLexem` it is a single current token overwritten on each `next_lex()`, so take a copy if you need to keep it. `TParser` pre-tokenizes into a vector, so its `const TLex&` references are stable for the parser's lifetime.

Other features: per-instance letter tables (`ex_word_symbols_first`, `ex_word_symbols`), multi-character operators (`add_ex_exSym`), line/column tracking on every token, save/restore state for backtracking, optional `QString` support.

## Files

| File | Contents |
|------|----------|
| `lexer.h / lexer.cpp` | `TLexem`, `TStr`, `TTextStorage`, encodings |
| `tparser.h / tparser.cpp` | `TParser`, declarative parsing, `TState` |

## Lexer

`TLex` is a lightweight value type (two ints, a double, a `TStr`). `TLexem` produces one token at a time - `cur()` returns a reference valid only until the next `next_lex()` call. Copy when you need to keep a token.

```cpp
#include "lexer.h"
using namespace tlex;

// Input: "int x := 2 <= 3;"
// "<=" registered as a compound symbol: lex.add_ex_exSym( U"<=", CODE_LE);

TTextStorage storage;
storage.assign(input, TTextStorage::TEncoding::ASCII);
TLexem lex;
lex.assign(storage.c_str(), storage.length());
lex.end_of_init();

TLex t1 = lex.cur();  // t1.is_word()   t1.v_s == "int"
lex.next_lex();
TLex t2 = lex.cur();  // t2.is_word()   t2.v_s == "x"
lex.next_lex();
TLex t3 = lex.cur();  // t3.is_sym()    t3.v_s == ":="
lex.next_lex();
TLex t4 = lex.cur();  // t4.is_int()    t4.v_i == 2
lex.next_lex();
TLex t5 = lex.cur();  // t5.is_sym()    t5.v_s == "<="
lex.next_lex();
TLex t6 = lex.cur();  // t6.is_int()    t6.v_i == 3
```

Iterating all tokens:

```cpp
while (!lex.is_eof())
{
    TLex t = lex.cur();
    if      (t.is_word())  printf("word  %s\n",  t.v_s.to_std_string().c_str());
    else if (t.is_int())   printf("int   %u\n",  t.v_i);
    else if (t.is_float()) printf("float %g\n",  t.v_f);
    else if (t.is_sym())   printf("sym   %s\n",  t.v_s.to_std_string().c_str());
    lex.next_lex();
}
```

## Parser

`TParser` pre-tokenizes the entire input into a `TLex` vector, so `get_*` and `cur()` return stable `const TLex&` references that remain valid for the lifetime of the parser. Backtracking is just an index into that vector.

### Declarative: `parse()`

Parse and assign in one call. Wrappers (`Word`, `Int`, `Sym`, ...) determine what token is accepted and where the value goes.

```cpp
#include "tparser.h"
using namespace tlex;

enum { CODE_ASSIGN = 1000, CODE_LE };

const char* input = "int x := 2 <= 3;";
TParser p;
p.add_ex_exSym(U":=", CODE_ASSIGN);
p.add_ex_exSym(U"<=", CODE_LE);
p.assign(input);
p.end_of_init();

TStr type, var, op;
int  v1, v2;

p.parse({ Word(type), Word(var), ThisSym(":="), Int(v1), Sym(op), Int(v2), ';' });
// type == "int"
// var  == "x"
// v1   == 2
// op   == "<="
// v2   == 3
```

`int` and `std::string` can be passed directly - they wrap into `Int` and `Word` automatically. Wrappers are required for `Sym`, `Str`, `ThisSym`, and `ThisWord`:

```cpp
std::string type, var, op;
int  v1, v2;

p.parse({ type, var, ThisSym(":="), v1, Sym(op), v2, ';' });
// type == "int"
// var  == "x"
// v1   == 2
// op   == "<="
// v2   == 3
```

### Manual: `get_` / `is_`

For variable-length structures. The comma drives the loop:

```cpp
// Input: "transform(scale, 2, rotate, 90)"

p.expected_word();           // function name
p.expected_this_sym("(");

if (!p.is_this_sym(")"))
{
    do
    {
        if      (p.is_word()) printf("word  %s\n", p.get_word().v_s.to_std_string().c_str());
        else if (p.is_int())  printf("int   %u\n", p.get_int().v_i);
    }
    while (p.get_this_sym(","));   // comma present → next argument
}

p.expected_this_sym(")");
```

### Backtracking

```cpp
// Input is either "label:" or just "name"

TState saved = p.get_state();
std::string name;

if (p.parse({ Word(name), ThisSym(":") }))
    printf("label: %s\n", name.c_str());
else
{
    p.restore_state(saved);
    if (p.parse({ Word(name) }))
        printf("name: %s\n", name.c_str());
}
```
## Case / Opt / Expected semantics

- `Case({alt1, alt2, ...})` tries alternatives in order and commits to the
  first one that allows the *rest of the pattern* to match. If the tail
  fails, the parser backtracks and tries the next alternative.
- `Opt({...})` matches its block 0 or 1 times. If matching the block makes
  the tail fail, the parser retries without consuming it.
- `Expected({...})` is a cut (as `!` in Prolog): once reached, every item
  must match — a mismatch raises a parse error instead of backtracking.
- Captured variables are assigned only when the whole `parse()` succeeds;
  a failed parse leaves them untouched and restores the stream position.


## Options

```cpp
p.set_C_style(true);              // strings with \n \t \\ etc.
p.set_end_ofLine_comment( "//" );   // line comments
p.set_open_comment( "/*" );         // block comments
p.set_close_comment( "*/" );
p.ex_word_symbols_first( "@$" );    // @ and $ can start an identifier
p.ex_word_symbols( "-" );           // - can appear inside an identifier
p.add_ex_exSym( U"<=", CODE_LE);   // compound operators
p.add_ex_exSym( U":=", CODE_ASSIGN);
```

## QString

Add `namespace LexerConfig { enum { QString_ENABLE = 1 }; }` before `#include "lexer.h"`.  
With `Enable=0` everything compiles without Qt; calling the Qt path gives a `static_assert`.

## Requirements

C++17, standard library only.
