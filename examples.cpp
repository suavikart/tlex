// examples.cpp — наглядные примеры использования TLexem / TParser
//
// Каждый пример самодостаточен: можно скопировать функцию и запустить.
// Для компиляции: g++ -std=c++17 examples.cpp lexer.cpp tparser.cpp -o examples
//
// Содержание:
//   1.  TLexem — прямая работа с лексером
//   2.  TParser::parse() — декларативный разбор
//   3.  INI-файл (секции, ключ=значение, комментарии)
//   4.  Простые выражения: get_/is_ вручную
//   5.  CSV — разделитель-запятая как символ слова не подходит, пример через is_/get_
//   6.  Расширение алфавита: @переменные, $переменные
//   7.  QString-интеграция (компилируется только при Qt)

#include "tparser.h"
#include <cstdio>

using namespace tlex;

// ─────────────────────────────────────────────────────────────────────────────
// 1. TLexem напрямую: токенизируем строку и печатаем токены
// ─────────────────────────────────────────────────────────────────────────────
void example_lexem_tokens()
{
    printf("\n── 1. TLexem: токенизация ──────────────────────────────────────\n");

    TTextStorage storage;
    storage.assign("answer = 42 + 3.14", TTextStorage::TEncoding::ASCII);

    TLexem lex;
    lex.assign(storage.c_str(), storage.length());
    lex.end_of_init();

    while (!lex.is_eof())
    {
        const TLex& t = lex.cur();
        if      (t.is_word())  printf("WORD    : %s\n",    t.v_s.to_std_string().c_str());
        else if (t.is_int())   printf("INTEGER : %u\n",    t.v_i);
        else if (t.is_float()) printf("FLOAT   : %g\n",    t.v_f);
        else if (t.is_sym())   printf("SYMBOL  : '%c'\n",  (char)t.v_i);
        lex.next_lex();
    }
    // Вывод:
    //   WORD    : answer
    //   SYMBOL  : '='
    //   INTEGER : 42
    //   SYMBOL  : '+'
    //   FLOAT   : 3.14
}

void example_eval_expr()
{
     using namespace tlex;
     struct TEval
     {
          static double atom(TLexem &lex)
          {
               auto lx = lex.cur();
               switch (lx.type)
               {
               case lex_INTEGER: return lex.get_int  ().v_i;
               case lex_FLOAT:   return lex.get_float().v_f;
               case lex_SYMBOL:
                    if (lex.get_this_sym("("))
                    {
                         double res = expr(lex);
                         lex.expected_this_sym(")");
                         return res;
                    }
               default: lex.err().error(lx, lex_OTHER,"Unknown lexem ", lx.v_s);
               }
               return 0;
          }
          static double unar(TLexem& lex)
          {
               double sign = 1;
               while (!lex.is_eof())
               {
                    if (lex.get_this_sym("+")) {}
                    else
                    if (lex.get_this_sym("-")) sign = -sign;
                    else
                         break;
               }
               return sign * atom(lex);
          }
          static double mul(TLexem& lex)
          {
               double left = unar(lex);
               while (!lex.is_eof())
               {
                    if (lex.get_this_sym("*")) 
                         left *= unar(lex);
                    else
                    if (lex.get_this_sym("/"))
                         left /= unar(lex);
                    else
                         break;
               }
               return left;
          }
          static double sum(TLexem& lex)
          {
               double left = mul(lex);
               while (!lex.is_eof())
               {
                    if (lex.get_this_sym("+")) 
                         left += mul(lex);
                    else
                    if (lex.get_this_sym("-"))
                         left -= mul(lex);
                    else
                         break;
               }
               return left;
          }
          static double expr(TLexem& lex) { return sum(lex); }
     };
     TLexem lex;

     lex.assign(U" 123.4+(-234+68.7)*876");
     lex.end_of_init();

     const double res = TEval::expr(lex);
     printf("result = %lf\n", res);
}



// ─────────────────────────────────────────────────────────────────────────────
// 2. TParser::parse() — декларативный разбор одного присваивания
//    "имя = число"
// ─────────────────────────────────────────────────────────────────────────────
void example_parser_assign()
{
    printf("\n── 2. TParser: декларативный разбор ────────────────────────────\n");

    using namespace tlex;

    TParser p;
    p.assign("width = 1920");
    p.end_of_init();

    std::string name;
    int         value = 0;

    // Один вызов parse: слово, '=', целое — всё сразу
    TState ok = p.parse({ Word(name), ThisSym("="), Int(value) });

    if (ok)
        printf("name=%s  value=%d\n", name.c_str(), value);
    // Вывод: name=width  value=1920
}

// ─────────────────────────────────────────────────────────────────────────────
// 3. INI-файл
//    [section]
//    key = value   ; комментарий
// ─────────────────────────────────────────────────────────────────────────────
void example_ini()
{
    printf("\n── 3. INI-файл ─\n");

    const char* ini = R"pini(
        [window]
        width  = 1920
        height = 1080
        [network]
        host = localhost
        port = 8080
	)pini";

    using namespace tlex;

    TParser p;
    p.set_end_ofLine_comment(";");   // '; ...' до конца строки — комментарий
    p.assign(ini);
    p.end_of_init();

    // Шаблон: [ имя ]
    auto parse_section = [&](std::string& name) -> bool {
        return (bool)p.parse({ ThisSym("["), Word(name), ThisSym("]") });
    };

    // Шаблон: ключ = значение  (значение — слово или целое)
    auto parse_kv_word = [&](std::string& k, std::string& v) -> bool {
        return (bool)p.parse({ Word(k), ThisSym("="), Word(v) });
    };
    auto parse_kv_int = [&](std::string& k, int& v) -> bool {
        return (bool)p.parse({ Word(k), ThisSym("="), Int(v) });
    };

    std::string section, key, sval;
    int ival = 0;

    while (!p.is_eof())
    {
        if (parse_section(section))
        {
            printf("[%s]\n", section.c_str());
        }
        else if (parse_kv_int(key, ival))
        {
            printf("  %s = %d  (int)\n", key.c_str(), ival);
        }
        else if (parse_kv_word(key, sval))
        {
            printf("  %s = %s  (word)\n", key.c_str(), sval.c_str());
        }
        else
        {
            // Нераспознанный токен — пропустить (защита от зависания)
            p.next();
        }
    }
    // Вывод:
    //   [window]
    //     width  = 1920  (int)
    //     height = 1080  (int)
    //   [network]
    //     host = localhost  (word)
    //     port = 8080  (int)
}

// ─────────────────────────────────────────────────────────────────────────────
// 4. Простые выражения: get_/is_ вручную
//    Разбираем: имя ( арг1, арг2, ... )
// ─────────────────────────────────────────────────────────────────────────────
void example_function_call()
{
    printf("\n── 4. Вызов функции: name(arg1, arg2, ...) ─────────────────────\n");

    TParser p;
    p.assign("transform(scale, 2, rotate, 90)");
    p.end_of_init();

    // имя функции
    const TLex& fn = p.expected_word();
    printf("function: %s\n", fn.v_s.to_std_string().c_str());

    p.expected_this_sym("(");

    printf("args:");

    // Первый аргумент (если скобка не закрыта сразу)
    if (!p.is_this_sym(")"))
    {
        do
        {
            if (p.is_int())
            {
                const TLex& n = p.get_int();
                printf("  int(%u)", n.v_i);
            }
            else if (p.is_word())
            {
                const TLex& w = p.get_word();
                printf("  word(%s)", w.v_s.to_std_string().c_str());
            }
            else break; // что-то неожиданное — выходим
        }
        while (p.get_this_sym(","));   // есть запятая → следующий аргумент
    }

    p.expected_this_sym(")");
    printf("\n");
    // Вывод:
    //   function: transform
    //   args:  word(scale)  int(2)  word(rotate)  int(90)
}

// ─────────────────────────────────────────────────────────────────────────────
// 5. CSV: строки через запятую
//    Запятая — явный разделитель: читаем значение, затем get_this_sym(",").
// ─────────────────────────────────────────────────────────────────────────────
void example_csv()
{
    printf("\n── 5. CSV ──────────────────────────────────────────────────────\n");

    TParser p;
    p.set_C_style(true);           // строки в кавычках с escape
    p.assign(R"(Alice, "Bob, Jr.", 42, 3.14)");
    p.end_of_init();

    auto read_one = [&](int col) -> bool
    {
        if (p.is_str())
        {
            const TLex& s = p.get_str();
            printf("col%d: string \"%s\"\n", col, s.v_s.to_std_string().c_str());
            return true;
        }
        if (p.is_float())
        {
            const TLex& f = p.get_float();
            printf("col%d: float  %g\n", col, f.v_f);
            return true;
        }
        if (p.is_int())
        {
            const TLex& n = p.get_int();
            printf("col%d: int    %u\n", col, n.v_i);
            return true;
        }
        if (p.is_word())
        {
            const TLex& w = p.get_word();
            printf("col%d: word   %s\n", col, w.v_s.to_std_string().c_str());
            return true;
        }
        return false;
    };

    int col = 1;
    if (read_one(col))
        while (p.get_this_sym(","))   // есть запятая → следующее поле
            read_one(++col);

    // Вывод:
    //   col1: word   Alice
    //   col2: string "Bob, Jr."
    //   col3: int    42
    //   col4: float  3.14
}

// ─────────────────────────────────────────────────────────────────────────────
// 6. Расширение алфавита: @переменные и $переменные
//    ex_word_symbols_first добавляет @ и $ как первый символ слова.
// ─────────────────────────────────────────────────────────────────────────────
void example_extended_words()
{
    printf("\n── 6. Расширенный алфавит: @var и $var ─────────────────────────\n");

    TParser p;
    p.ex_word_symbols_first("@$");   // @ и $ — начало слова
    p.assign("$price = @discount + 10");
    p.end_of_init();

    while (!p.is_eof())
    {
        if (p.is_word())
        {
            std::string w = p.cur().v_s.to_std_string();
            printf("word: %s\n", w.c_str());
            p.next();
        }
        else if (p.is_int())
        {
            printf("int:  %u\n", p.cur().v_i);
            p.next();
        }
        else
        {
            if (p.is_sym())
                printf("sym:  '%c'\n", (char)p.cur().v_i);
            p.next();
        }
    }
    // Вывод:
    //   word: $price
    //   sym:  '='
    //   word: @discount
    //   sym:  '+'
    //   int:  10
}

// ─────────────────────────────────────────────────────────────────────────────
// 7. Case: разбор с альтернативами — объявление переменной
//    "int name" | "float name" | "string name"
// ─────────────────────────────────────────────────────────────────────────────
void example_case()
{
    printf("\n── 7. Case: альтернативы в parse() ────────────────────────────\n");

    using namespace tlex;

    const char* sources[] = {
        "int counter",
        "float ratio",
        "string label",
    };

    for (const char* src : sources)
    {
        TParser p;
        p.assign(src);
        p.end_of_init();

        std::string type_name, var_name;

        TState ok = p.parse({
            Case({
                { ThisWord("int"),    Word(type_name) },
                { ThisWord("float"),  Word(type_name) },
                { ThisWord("string"), Word(type_name) },
            }),
            Word(var_name)
        });

        if (ok)
            printf("type=%-8s  name=%s\n", type_name.c_str(), var_name.c_str());
    }
    // Вывод:
    //   type=int       name=counter
    //   type=float     name=ratio
    //   type=string    name=label
}

// ─────────────────────────────────────────────────────────────────────────────
// 8. Сохранение/восстановление позиции: откат при неудаче
//    Пробуем разобрать "имя:" (метку), иначе — просто имя.
// ─────────────────────────────────────────────────────────────────────────────
void example_save_restore()
{
    printf("\n── 8. Откат: save/restore_state ───────────────────────────────\n");

    TParser p;
    p.assign("loop: x = 1  plain  y = 2");
    p.end_of_init();

    while (!p.is_eof())
    {
        TState saved = p.get_state();

        // Попытка: имя ':'  → это метка
        std::string name;
        if (p.parse({ Word(name), ThisSym(":") }))
        {
            printf("label: %s\n", name.c_str());
            continue;
        }

        // Откат — пробуем разобрать как просто слово
        p.restore_state(saved);

        if (const TLex& w = p.get_word())
        {
            printf("word:  %s\n", w.v_s.to_std_string().c_str());
            continue;
        }

        // Всё остальное — пропускаем
        p.next();
    }
    // Вывод:
    //   label: loop
    //   word:  x
    //   sym пропущен (=)
    //   int пропущен (1)
    //   word:  plain
    //   word:  y
    //   sym пропущен (=)
    //   int пропущен (2)
}

// ─────────────────────────────────────────────────────────────────────────────
// 9. Многострочный текст, позиции токенов (lin/col)
// ─────────────────────────────────────────────────────────────────────────────
void example_positions()
{
    printf("\n── 9. Позиции токенов (lin, col) ───────────────────────────────\n");

    TParser p;
    p.assign(R"(first line
second = 42
third)");
    p.end_of_init();

    while (!p.is_eof())
    {
        const TLex& t = p.cur();
        if (t.is_word())
            printf("  (%d,%d) WORD %s\n", t.lin, t.col, t.v_s.to_std_string().c_str());
        else if (t.is_int())
            printf("  (%d,%d) INT  %u\n", t.lin, t.col, t.v_i);
        else if (t.is_sym())
            printf("  (%d,%d) SYM  '%c'\n", t.lin, t.col, (char)t.v_i);
        p.next();
    }
    // Вывод:
    //   (1,1) WORD first
    //   (1,7) WORD line
    //   (2,1) WORD second
    //   (2,8) SYM  '='
    //   (2,10) INT  42
    //   (3,1) WORD third
}

// ─────────────────────────────────────────────────────────────────────────────
// 10. UTF-8: русские строки
// ─────────────────────────────────────────────────────────────────────────────
void example_utf8()
{
    printf("\n── 10. UTF-8 ───────────────────────────────────────────────────\n");

    TTextStorage storage;
    storage.assign_from_utf8("'ширина' = 1920");

    TLexem lex;
    lex.assign(storage.c_str(), storage.length());
    lex.end_of_init();

    while (!lex.is_eof())
    {
        const TLex& t = lex.cur();
        if (t.is_str())
            printf("STRING    : '%s'\n", t.v_s.to_std_string().c_str());
        else if (t.is_int())
            printf("INTEGER : %u\n", t.v_i);
        else if (t.is_sym())
            printf("SYMBOL  : '%c'\n", (char)t.v_i);
        lex.next_lex();
    }
    // Вывод:
    //   WORD    : ширина
    //   SYMBOL  : '='
    //   INTEGER : 1920
}

// ─────────────────────────────────────────────────────────────────────────────

int main()
{
     using namespace tlex;
     enum { CODE_ASSIGN= 1000, CODE_LE };

     const char *input = "int x := 2 <= 3;";
     TParser p;
     p.add_ex_exSym(U":=", CODE_ASSIGN);
     p.add_ex_exSym(U"<=", CODE_LE);
     p.assign(input);
     p.end_of_init();

     std::string type, var, op;
     int  v1, v2;

     p.parse({ type, var, ThisSym(":="), v1, Sym(op), v2, ';' });
     // type == "int"
     // var  == "x"
     // v1   == 2
     // op   == "<="
     // v2   == 3


    example_lexem_tokens();
    example_eval_expr();
    example_parser_assign();
    example_ini();
    example_function_call();
    example_csv();
    example_extended_words();
    example_case();
    example_save_restore();
    example_positions();
    example_utf8();

    printf("\nDone.\n");
    return 0;
}
