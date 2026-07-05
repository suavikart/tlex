// TLex / TParser - lightweight C++ lexer and parser
// Copyright (c) 1995–2026 Suavik  |  github.com/suavikart/tlex
// tg: t.me/Suavik  |  mail: gsuavik@gmail.com  |  instagram.com/suavikgenius/
// MIT License - free to use and modify, keep this notice.

#pragma once

#include <algorithm>
#include <cmath>
#include <cfloat>
#include <cstdint>
#include <cstring>
#include <cstdio>
#include <string>
#include <type_traits>
#include <vector>

// ── Forward declaration: позволяет хранить QString* без #include <QString> ───
class QString;

namespace tlex {

// ═══════════════════════════════════════════════════════════════════════════
// Поддержка внешнего строкового типа (QString).
//
//   namespace LexerConfig { enum { QString_ENABLE = 1 }; }
//
// При Enable=0 - всё компилируется без Qt, попытка вызвать Qt-путь даёт
//   static_assert.
// При Enable=1 - TU, включающий lexer.h, должен подключить <QString> ДО него.
//   Тела шаблонов компилируются лениво - только при фактическом вызове.
// ═══════════════════════════════════════════════════════════════════════════

namespace LexerConfig
{
     enum { QString_ENABLE = 0 };   // ← единственная точка переключения
}

typedef enum
{
       lex_EOF
     , lex_STRING
     , lex_WORD
     , lex_SYMBOL
     , lex_FLOAT
     , lex_INTEGER
     , lex_ENDOFLINE
     , lex_ERROR
} lex_TYPE;

enum
{
      lex_ERR_DOUBLE_OWERLOW
    , lex_ERR_DOUBLE_UNDERFLOW
    , lex_ERR_NUMBER_BAD_POSTFIX
    , lex_ERR_HEXIMAL_EMPTY
    , lex_ERR_HEXIMAL_POSTFIX
    , lex_ERR_BINARY_POSTFIX

    , lex_ERR_ADD_EMPTY_SYMBOL
    , lex_ERROR_ADD_TOO_LONG_SYMBOL
    , lex_ERR_UNCLOSED_STRING

    , lex_OTHER
};

enum
{
     parse_EXPECTED
   , parse_SYNTAX_USER_ERROR
};

struct Fail {};

// позиция в разборе
struct TPos
{
     int col = 1, lin = 1;
     TPos() {}
     TPos(int c, int l) { col = c; lin = l; }
     void set_pos(const TPos& pos) { col = pos.col; lin = pos.lin; }

     void nextLine()
     {
          col = 0;
          ++lin;
     }
     void nextCol()
     {
          ++col;
     }
};

using TChar = char32_t;

// ── Диспетчер приведения TStr -> T ────
// Специализации для std-типов - здесь.
// Специализация для QString - в tparser.h (после определения TQBridge).
template<class T>
struct TStrCaster
{
     // Неизвестный тип: явная ошибка компиляции
     static T go(const struct TStr&)
     {
          static_assert(sizeof(T) == 0,
               "TStr::cast_to<T>: unsupported type. "
               "Supported: std::string, std::u32string, QString (requires LexerConfig::QString_ENABLE=1).");
          return T{};
     }
};

// строка in place
struct TStr
{
     const TChar* str;
     int length;

     void assign(const TChar* _str)
     {
          str = _str;
          length = 0;
          while (str[length]) ++length;
     }
     void assign(const TChar* _str, int _len)
     {
          str = _str;
          length = _len;
     }
     void expand() { ++length; }

     std::string to_std_string() const; // UTF-8 (для совместимости с std::string)
     void to_std_string(std::string& res) const;

     // Унифицированное приведение: cast_to<std::string>(), cast_to<std::u32string>(), cast_to<QString>()
     // Специализации TStrCaster<T> добавляются по месту (std - ниже, QString - в tparser.h).
     template<class T>
     T cast_to() const { return TStrCaster<T>::go(*this); }

     const TChar* const_char(int idx) const { return str + idx; }

     TStr() : str(U""), length(0) {}
     TStr(const TChar* _str) { assign(_str); }
     TStr(const TChar* _str, int _len) { str = _str; length = _len; }
     TStr(const TStr  & s) { str = s.str; length = s.length; }

     bool equ(const char       * b) const;          // ASCII-only
     bool equ(const std::string& s) const;
     bool equ(const TStr       & s) const;
     bool equ(const TChar      * b) const;
     // Сравнение первых length символов с нетерминированным буфером
     // (используется в load_symbol, где p указывает в середину текста)
     bool equ_prefix(const TChar* p) const;

     bool empty() const { return length == 0; }

     bool operator==(const char* s) const { return equ(s); }
     bool operator!=(const char* s) const { return !equ(s); }
     bool operator==(const std::string& s) const { return equ(s); }
     bool operator!=(const std::string& s) const { return !equ(s); }
     bool operator==(const TStr  & s) const { return equ(s); }
     bool operator!=(const TStr  & s) const { return !equ(s); }
     bool operator==(const TChar* s) const { return equ(s); }
     bool operator!=(const TChar* s) const { return !equ(s); }
};

// ── TStrCaster: специализации для стандартных типов ───────────────────────────
template<>
struct TStrCaster<std::string>
{
     static std::string go(const TStr& s) { return s.to_std_string(); }
};

template<>
struct TStrCaster<std::u32string>
{
     static std::u32string go(const TStr& s)
     {
          return std::u32string(s.str, s.str + s.length);
     }
};


// ── Тонкий интерфейс: контракт внешнего строкового типа (для парсера) ─────────
// Сигнатуры используют указатель на неполный тип - допустимо в объявлениях.
struct IExtString
{
     virtual bool match(const QString* self, const TStr& lex) const = 0;
     virtual void store(      QString* self, const TStr& src) const = 0;
     virtual void store(      QString* self, unsigned    v)   const = 0;
     virtual void store(      QString* self, double      v)   const = 0;
protected:
     ~IExtString() = default;
};

// ── Мост: статические шаблонные помощники ─────────────────────────────────────
template<int Enable> struct TQBridge             // заглушка Enable=0
{
     template<class Q>
     static const IExtString* ext()
     { static_assert(Enable, "QString disabled: set LexerConfig::QString_ENABLE=1"); return nullptr; }

     template<class Q>
     static bool match(const Q*, const TStr&)
     { static_assert(Enable, "QString disabled: set LexerConfig::QString_ENABLE=1"); return false; }

     template<class R, class S>
     static R cast(const S&)
     { static_assert(Enable, "QString disabled: set LexerConfig::QString_ENABLE=1"); return R{}; }

     template<class Q, class TStorage>
     static void assign_to_storage(TStorage&, const Q&)
     { static_assert(Enable, "QString disabled: set LexerConfig::QString_ENABLE=1"); }

     // Загрузка текста: полный TParser (обновляет textStorage + lexem + currentIdx)
     template<class Q, class P>
     static void assign_src(P&, const Q&)
     { static_assert(Enable, "QString disabled: set LexerConfig::QString_ENABLE=1"); }
};

template<> struct TQBridge<1>                    // реализация Enable=1
{
     // UTF-16 → char32_t decode без выделения памяти.
     template<class Q>
     static bool match(const Q* self, const TStr& lex)
     {
          const unsigned short* u16   = self->utf16();
          const int             u_end = self->size();
          int ui = 0, li = 0;
          while (ui < u_end && li < lex.length)
          {
               char32_t       cp;
               unsigned short hi = u16[ui];
               if (hi >= 0xD800 && hi <= 0xDBFF && ui + 1 < u_end)
               {
                    unsigned short lo = u16[ui + 1];
                    if (lo >= 0xDC00 && lo <= 0xDFFF)
                    { cp = 0x10000u + ((char32_t)(hi-0xD800)<<10)+(lo-0xDC00); ui+=2; }
                    else { cp = hi; ++ui; }
               }
               else { cp = hi; ++ui; }
               if (cp != lex.str[li]) return false;
               ++li;
          }
          return ui == u_end && li == lex.length;
     }

     template<class R, class S>
     static R cast(const S& s) { return R::fromUcs4(s.str, s.length); }

     // Только TTextStorage - для лексера без парсера
     // TStorage - шаблонный параметр: TEncoding как зависимое имя → ленивая проверка
     template<class Q, class TStorage>
     static void assign_to_storage(TStorage& ts, const Q& src)
     {
          const auto b = src.toUtf8();
          ts.assign(b.constData(), TStorage::TEncoding::UTF8);
     }

     // Полный вариант - для TParser: делегирует assign_to_storage, затем обновляет lexem
     template<class Q, class P>
     static void assign_src(P& p, const Q& src)
     {
          assign_to_storage(p.m_textStorage, src);   // TStorage выведен из p - зависимый тип
          p.m_lexem.assign(p.m_textStorage.c_str(),
                           static_cast<int>(p.m_textStorage.length()));
          p.m_currentIdx = 0;
     }

     template<class Q>
     static const IExtString* ext();             // определение после TExtString
};

// ── Конкретная реализация IExtString для типа Q ───────────────────────────────
template<class Q>
struct TExtString final : IExtString
{
     bool match(const QString* self, const TStr& lex) const override
     { return TQBridge<1>::match(static_cast<const Q*>(self), lex); }
     void store(QString* self, const TStr& src) const override
     { *static_cast<Q*>(self) = Q::fromUcs4(src.str, src.length); }
     void store(QString* self, unsigned v) const override
     { *static_cast<Q*>(self) = Q::number(static_cast<int>(v)); }
     void store(QString* self, double v) const override
     { *static_cast<Q*>(self) = Q::number(v); }
     static const IExtString* instance()
     { static const TExtString s; return &s; }
};

template<class Q>
inline const IExtString* TQBridge<1>::ext() { return TExtString<Q>::instance(); }

using QB = TQBridge<LexerConfig::QString_ENABLE>;

// ── SFINAE-ограничитель: активируется только для типов с .toUcs4() ─────────────
template<class Q>
using if_qstr = std::void_t<decltype(std::declval<const Q&>().toUcs4())>;

// ── TStrCaster<QString>: ленивая специализация через шаблонный метод ──────────
template<>
struct TStrCaster<QString>
{
     template<class Q = QString>
     static Q go(const TStr& s) { return QB::template cast<Q>(s); }
};

struct TParseError
{
     // Используется append без очистки, чтобы была возможность копить информацию об ошибке на разных этапах
     std::string data;

     virtual void on_error(TPos pos, const char* msg, int code)
     {
          data = msg;
          throw data;
     }
     void error(TPos pos, int code) 
     {
          on_error(pos, data.c_str(), code);
     }
     template<class ...E>
     void error(TPos pos, int code, TStr str, E... other) {  str.to_std_string( data ); error(pos, code, other...); }
     template<class ...E>
     void error(TPos pos, int code, const char* msg, E... other) { data += msg;  error(pos, code, other...); }
     template<class ...E>
     void error(TPos pos, int code, int x, E... other) { data += std::to_string(x);  error(pos, code, other...); }
     template<class ...E>
     void error(TPos pos, int code, const std::string &x, E... other) { data += x;  error(pos, code, other...); }
     template<class ...E>
     void error(TPos pos, int code, char x, E... other) { data += x;  error(pos, code, other...); }
};


// тип, который будет возвращать лексический анализатор
struct TLex : public TPos
{
     TStr        v_s;
     unsigned    v_i;
     double      v_f;
     const char* v_errMsg = nullptr; // для ошибок (ASCII)

     lex_TYPE    type;
     bool        ok;

     operator bool() const { return ok; }
     TLex(){ ok = false; }

     TLex(TPos pos) : TPos(pos) { ok = true; }
     TLex(Fail) { ok = false; }
     TLex(Fail, TPos pos) : TPos(pos) { ok = false; }
     TLex(const TChar* str, int length, TPos pos)        : TPos(pos) { v_s = str; type = lex_WORD;              ok = true; }
     TLex(const TChar* str, int length, int q, TPos pos) : TPos(pos) { v_s = str; type = lex_STRING;   v_i = q; ok = true; }
     TLex(char        c, TPos pos) : TPos(pos) { v_i = c; type = lex_SYMBOL;  ok = true; }
     TLex(double      d, TPos pos) : TPos(pos) { v_f = d; type = lex_FLOAT;   ok = true; }
     TLex(unsigned    u, TPos pos) : TPos(pos) { v_i = u; type = lex_INTEGER; ok = true; }

     bool is_word     ()                 const { return type==lex_WORD; }
     bool is_this_word(const char* word) const { return type==lex_WORD && v_s.equ(word); }
     bool is_this_word(const TStr& word) const { return type==lex_WORD && v_s.equ(word); }
     bool is_this_word(const std::string& word) const { return type==lex_WORD && v_s.equ(word); }
     bool is_sym      ()                 const { return type==lex_SYMBOL; }
     bool is_this_sym (int code)         const { return type==lex_SYMBOL && v_i==code; }
     bool is_this_sym (const char* sym)  const { return type==lex_SYMBOL && v_s.equ(sym); }
     bool is_this_sym (const TStr& sym)  const { return type == lex_SYMBOL && v_s.equ(sym); }
     bool is_this_sym (const std::string& sym) const { return type == lex_SYMBOL && v_s.equ(sym); }
     bool is_str      ()                 const { return type==lex_STRING; }
     bool is_float    ()                 const { return type==lex_FLOAT || type==lex_INTEGER; }
     bool is_int      ()                 const { return type==lex_INTEGER; }
     bool is_eof      ()                 const { return type==lex_EOF; }

private:
     TLex(int);
     TLex(bool);
     operator int() const;
};

struct TPrinter
{
     std::string data;

     void operator()() {}

     template<typename... E>
     void operator()(const char* msg, E&&... other) {
          data += msg;
          operator()(other...);
     }

     template<typename... E>
     void operator()(const std::string& x, E&&... other) {
          data += x;
          operator()(other...);
     }

     template<typename... E>
     void operator()(const TStr& msg, E&&... other) {
          msg.to_std_string(data);
          operator()(other...);
     }

     template<typename... E>
     void operator()(char x, E&&... other) {
          data += x;
          operator()(other...);
     }

     // Специализация для TLex
     template<typename... E>
     void operator()(const TLex& lex, E&&... other) {
          switch (lex.type) {
          case lex_EOF:       data += "eof"; break;
          case lex_STRING:    data += "STRING[";  operator()(lex.v_s, "]"); break;
          case lex_WORD:      data += "WORD[";    operator()(lex.v_s, "]"); break;
          case lex_SYMBOL:    data += "SYMBOL[";  operator()(lex.v_s, "]"); break;
          case lex_FLOAT:     data += "FLOAT[";   operator()(lex.v_f, "]"); break;
          case lex_INTEGER:   data += "INTEGER["; operator()(lex.v_i, "]"); break;
          case lex_ENDOFLINE: data += "eol";   break;
          case lex_ERROR:     data += "error"; break;
          }
          operator()(other...);
     }

     // Вывод позиции (TPos)
     template<typename... E>
     void operator()(const TPos& pos, E&&... other) {
          data += "(";
          operator()(pos.col, ",", pos.lin, ")");
          operator()(other...);
     }
     // Универсальная перегрузка для всего остального, что умеет в std::to_string
     template<typename T, typename... E>
     void operator()(const T& x, E&&... other) {
          data += std::to_string(x);
          operator()(std::forward<E>(other)...);
     }

};


// Хранилище для строк, требующих декодирования (escape-последовательности и т.п.)
// Указатели на std::u32string* стабильны при росте вектора, т.к. хранятся
// как указатели на heap-объекты (не inline в vector).
struct TStringStorage
{
     std::vector<std::u32string*> m_strings;

     TStringStorage() {}
     ~TStringStorage() { clear(); }

     // Запрещаем копирование - владеет heap-объектами
     TStringStorage(const TStringStorage&) = delete;
     void operator=(const TStringStorage&) = delete;

     // Выделить новую строку с заданной начальной ёмкостью.
     // Возвращённый указатель стабилен на всё время жизни TStringStorage.
     std::u32string* alloc(int reserve_capacity = 0)
     {
          std::u32string* s = new std::u32string();
          if (reserve_capacity > 0)
               s->reserve(static_cast<size_t>(reserve_capacity));
          m_strings.push_back(s);
          return s;
     }

     // Освободить все строки (например при повторном assign нового документа)
     void clear()
     {
          for (auto* p : m_strings)
               delete p;
          m_strings.clear();
     }

     int count() const { return static_cast<int>(m_strings.size()); }
};

struct TLexem
{
     enum class StringMode 
     {
          SIMPLE,   // без escape (аналог CStyle == false)
          CSTYLE,   // \n \t \\ и т.п. (текущий CStyle == true)
          PYTHON,   // Python‑подобные строки: \xNN, \uNNNN, \UNNNNNNNN, \N{…} (опционально)
          CPP,      // C++‑строки: \0..\377, \xNN, \uNNNN, \UNNNNNNNN
          RAW       // сырая C++‑строка: R"delim(…)delim"
     };

     struct TISLETTER
     {
          bool alpha[128];
          bool letter[128];

          TISLETTER()
          {
               for (int i = 0, sz = sizeof(alpha)/sizeof(alpha[0]); i < sz; ++i)
               {
                    alpha[i]  = (i >= '0' && i <= '9') || (i >= 'a' && i <= 'z') || (i >= 'A' && i <= 'Z') || (i == '_');
                    letter[i] =                           (i >= 'a' && i <= 'z') || (i >= 'A' && i <= 'Z') || (i == '_');
               }
          }
     };
     struct TLexDescr
     {
          TLex m_current;
          TPos m_pos;
          int  m_currentIdx;
     };

     static void copy_chars(TChar* dest, const TChar* s, int sz)
     {
          for (int i = 0; i < sz && (dest[i] = s[i]); ++i);
     }
     static void copy_chars(TChar* dest, const char* s, int sz)
     {
          for (int i = 0; i < sz && (dest[i] = s[i]); ++i);
     }

     enum { 
       MAX_COMMENT_STREAM = 4 
     , MAX_SYMBOL = 8
     };

     struct TExSym
     {
          TStr sym;
          int  code;
          TChar buff[MAX_SYMBOL];

          // Индекс первого элемента следующей группы (с другой первой буквой).
          // Заполняется в end_of_init(). Позволяет пропускать всю группу за O(1).
          int  nextGroup  = 0;
          // Число символов в группе, начинающихся с той же первой буквы.
          // Используется при поиске: если первая буква совпала, проверяем только
          // groupCount элементов, начиная с текущего.
          int  groupCount = 0;

          TExSym() { code = 0; nextGroup = 0; groupCount = 0; sym.assign(buff, 0); }
          explicit  TExSym(int _code) { sym.assign(buff, 0); code = _code; nextGroup = 0; groupCount = 0; }
          TExSym(const TExSym& s)
          {
               sym.assign(buff, s.sym.length);
               copy_chars(buff, s.buff, MAX_SYMBOL);
               code       = s.code;
               nextGroup  = s.nextGroup;
               groupCount = s.groupCount;
          }
          void operator = (const TExSym& s)
          {
               copy_chars(buff, s.buff, MAX_SYMBOL);  // сначала копируем данные
               sym.assign(buff, s.sym.length);     // sym.str = buff ЭТОГО объекта
               code       = s.code;
               nextGroup  = s.nextGroup;
               groupCount = s.groupCount;
          }
          // Порядок для stable_sort:
          // - лексикографически по содержимому (по коду символа char32_t)
          // - если один является префиксом другого - длинный идёт раньше (он "меньше")
          // Пример: "<=" < "<" < ">" < ">=" < "=>"
          bool operator<(const TExSym& o) const
          {
               const int minLen = sym.length < o.sym.length ? sym.length : o.sym.length;
               for (int i = 0; i < minLen; ++i)
               {
                    if (buff[i] != o.buff[i])
                         return buff[i] < o.buff[i];
               }
               // общий префикс - длинный символ идёт раньше
               return sym.length > o.sym.length;
          }
     };
private:
     TStr        m_text;
     TLex        m_current;
     TPos        m_pos;
     int         m_currentIdx;
     TChar endOfLineComment[MAX_COMMENT_STREAM];
     TChar openComment     [MAX_COMMENT_STREAM];
     TChar closeComment    [MAX_COMMENT_STREAM];
     TISLETTER         m_isletter;    // per-instance (default = standard alpha/letter tables)
     std::vector<TExSym> m_exSymbols;
     TStr              m_endOfLineComment;
     TStr              m_openComment;
     TStr              m_closeComment;
     bool              m_skipEOL = true;
     TStringStorage    m_stringStorage;

     TLexem(const TLexem&) = delete;
     void operator = (const TLexem&) = delete;
protected:
     TParseError       m_defaultError;
     TParseError     * m_error = &m_defaultError;
     StringMode        m_stringMode = StringMode::SIMPLE;
     bool              m_quoteAsSym = false;   // true → кавычки как символы, строки не читаются
     friend struct TParser;
public:
     void set_string_mode(StringMode mode) { m_stringMode = mode; }
     void set_C_style(bool c)
     {
          m_stringMode = c ? StringMode::CSTYLE : StringMode::SIMPLE;
     }

     // ── Расширения поведения лексера ─────────────────────────────────────────

     // Кавычки ' и " воспринимаются как обычные символы, строки не читаются.
     void set_quote_as_sym(bool asSym) { m_quoteAsSym = asSym; }

     // Символы, которые могут стоять на ПЕРВОМ месте в слове (например "@$").
     // Одновременно добавляются и в тело слова.
     // Только ASCII < 128; мультибайтовые символы игнорируются.
     void ex_word_symbols_first(const char* s);

     // Добавляет (state=true) или убирает (state=false) символы из тела слова.
     // Символ тела не может начинать слово - только продолжать.
     // Только ASCII < 128; мультибайтовые символы игнорируются.
     void ex_word_symbols(const char* s, bool state = true);

     TChar curChar ()      const { return m_text.str[m_currentIdx]; }
     TChar nextChar(int i) const { return m_text.str[m_currentIdx + i]; }

     TChar step_curChar()
     {
          const TChar u = m_text.str[m_currentIdx];
          if (u == U'\n')
               m_pos.nextLine();
          else
               m_pos.nextCol();
          ++m_currentIdx;
          return m_text.str[m_currentIdx];
     }

     bool is_digit (TChar c) const { return c >= U'0' && c <= U'9'; }

     void assign(const TStr str)
     {
          m_stringStorage.clear();   // старые строки больше не нужны
          m_text = str;
          m_currentIdx = 0;
          m_current.set_pos(TPos(1, 1));
     }
     void assign(const TChar* src, int len)
     {
          assign(TStr(src, len));
     }
     void assign(const TChar* src)
     {
          const TStr str(src);
          assign(TStr(src, str.length));
     }

     void set_error_handler(TParseError& errorHand) { m_error = &errorHand; }
     TParseError& err() const { return *m_error; }

     bool is_word     ()                 const { return m_current.is_word  (); }
     bool is_this_word(const char* word) const { return m_current.is_this_word(word); }
     bool is_this_word(const TStr&        word) const { return m_current.is_this_word(word); }
     bool is_this_word(const std::string& word) const { return m_current.is_this_word(word); }
     bool is_sym      ()                 const { return m_current.is_sym   (); }
     bool is_this_sym (int code)         const { return m_current.is_this_sym(code);  }
     bool is_this_sym (const char* sym)  const { return m_current.is_this_sym(sym);   }
     bool is_this_sym (const TStr& sym)  const { return m_current.is_this_sym(sym);   }
     bool is_this_sym (const std::string& sym) const { return m_current.is_this_sym(sym); }
     bool is_str      ()                 const { return m_current.is_str   (); }
     bool is_float    ()                 const { return m_current.is_float (); }
     bool is_int      ()                 const { return m_current.is_int   (); }
     bool is_eof      ()                 const { return m_current.is_eof   (); }

     TLex get_word     ();
     bool get_this_word(const char *word    );
     bool get_this_word(const TStr &w       );
     bool get_this_word(const std::string& w);
     TLex get_sym      ();
     bool get_this_sym (int code              );
     TLex get_this_sym (const char* sym       );
     bool get_this_sym (const std::string& sym);
     bool get_this_sym (const TStr& sym       );
     TLex get_str      ();
     TLex get_float    ();
     TLex get_int      ();
     TLex get_number   ();
     TLex get_eof      ();

     TLex expected_word     ();
     bool expected_this_word(const char *word);     // allways true
     bool expected_this_word(const std::string &w); // allways true
     bool expected_this_word(const TStr &w);        // allways true
     TLex expected_sym      ();
     bool expected_this_sym (int code);
     bool expected_this_sym (const char* sym);
     bool expected_this_sym (const std::string& sym);
     bool expected_this_sym (const TStr& sym);
     TLex expected_str      ();
     TLex expected_float    ();
     TLex expected_int      ();
     TLex expected_number   (); //   [+-]?(float|int)
     TLex expected_eof      ();

     TLexDescr get_state    () const { return { m_current, m_pos, m_currentIdx }; }
     void   restore_state(const TLexDescr& state)
     { 
          m_current    = state.m_current;
          m_pos        = state.m_pos;
          m_currentIdx = state.m_currentIdx;
     }

     static bool is_digit(char c) { return c >= '0' && c <= '9'; }

     bool is_letter(TChar c) const
     {
          if (c >= 128)
               return false;
          return m_isletter.alpha[static_cast<unsigned char>(c)];
     }

     // Может ли символ начинать слово (суперсет: letter + ex_word_symbols_first)
     bool is_letter_first(TChar c) const
     {
          if (c >= 128)
               return false;
          return m_isletter.letter[static_cast<unsigned char>(c)];
     }

     const TLex& cur() const { return m_current; }

     void set_end_ofLine_comment(const char*c)
     {
          copy_chars(endOfLineComment,c, MAX_COMMENT_STREAM);
     }
     void set_open_comment(const char* c)
     {
          copy_chars(openComment, c, MAX_COMMENT_STREAM);
     }
     void set_close_comment(const char* c)
     {
          copy_chars(closeComment, c, MAX_COMMENT_STREAM);
     }

     TLexem() : m_current(Fail(), TPos()) 
     { 
          openComment[0] = 0;
          closeComment[0] = 0;
          endOfLineComment[0] = 0;
          m_currentIdx = 0; 
     }
     int  add_ex_exSym(const TChar* exSym, int code); // <= >= и т.д.
     int  add_ex_exSym(const char*  exSym, int code); // ASCII
     int  add_ex_exSym_utf8(const char* utf8Sym, int code); // UTF-8
     int  get_sym_code(const TChar* exSym) const;
     int  get_sym_code(const char * exSym) const;
     const TChar *get_sym_str (int code) const;
     // Длина самого длинного зарегистрированного ex-символа, являющегося префиксом buf[0..len).
     // 0 - если ни один ex-символ не подходит (нужно для рантайм-разбора строк: str.get_sym).
     int  match_ex_symbol_len(const TChar* buf, int len) const;
     void end_of_init();

     void load_constant();
     void load_word();
     void load_string();
     void load_symbol();
     void next_lex();
private:
     bool is_error_postfix(const char *errStr, int errCode);
     bool load_hex_bin_constant();
     bool check_uint_postfix(const char* errStr, int errCode);
     bool try_load_raw_string();
};

///////////////////////////
struct TTextStorage
{
     std::u32string m_text32;

     int length() const { return static_cast<int>(m_text32.size()); }
     const TChar* c_str() const { return m_text32.c_str(); }

     enum class TEncoding { ASCII, UTF8, Win1251, KOI8R };

     // Основные функции загрузки
     void assign(const char* data, TEncoding code);             // null-terminated C-строка
     void assign(const std::string& data, TEncoding code);      // std::string (может содержать \0)
     void assign(const char32_t* data, int length);             // прямой UTF-32

     // Специальная функция для UTF-8 (удобный shortcut)
     // UTF-8 поступает как последовательность БАЙТ (не символов char!).
     // Т.е. это всегда multibyte-последовательность в кодировке UTF-8.
     void assign_from_utf8(const char* utf8_data);                     // null-terminated
     void assign_from_utf8(const std::string& utf8_data);              // std::string

     // Загрузка из внешнего строкового типа (QString и совместимые).
     // Доступно при использовании лексера без парсера.
     template<class Q, class = if_qstr<Q>>
     void assign(const Q& src) { QB::template assign_to_storage<Q>(*this, src); }

private:
     // Внутренние конвертеры (работают с размером, а не null-terminated)
     void from_ascii_bytes(const char* data, size_t len);
     void from_utf8_bytes(const char* data, size_t len);
     void from_cp_bytes(const char* data, size_t len, const char32_t* table);

     static const char32_t cp1251_to_unicode[256];
     static const char32_t koi8r_to_unicode[256];
};

} // namespace tlex
