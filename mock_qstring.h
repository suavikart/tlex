// Minimal QString mock for building the self-tests (tparser.cpp #if 1 block) without Qt.
// Not needed for normal use of the library.
#pragma once
// Минимальный mock QString для сборки тестов без Qt.
#include <string>
#include <vector>
#include <cstdio>

struct MockByteArray
{
    std::string s;
    const char* constData() const { return s.c_str(); }
};

class QString
{
    std::vector<unsigned short> u16; // UTF-16
public:
    QString() {}
    QString(const char* ascii) { for (const char* p = ascii; *p; ++p) u16.push_back((unsigned short)(unsigned char)*p); }

    const unsigned short* utf16() const { static unsigned short z = 0; return u16.empty() ? &z : u16.data(); }
    int size() const { return (int)u16.size(); }
    int utf16Size() const { return (int)u16.size(); }
    unsigned short utf16At(int i) const { return u16[(size_t)i]; }

    static QString fromUcs4(const char32_t* p, int len)
    {
        QString r;
        for (int i = 0; i < len; ++i)
        {
            char32_t cp = p[i];
            if (cp >= 0x10000)
            {
                cp -= 0x10000;
                r.u16.push_back((unsigned short)(0xD800 + (cp >> 10)));
                r.u16.push_back((unsigned short)(0xDC00 + (cp & 0x3FF)));
            }
            else r.u16.push_back((unsigned short)cp);
        }
        return r;
    }
    static QString number(int v)    { char b[32]; snprintf(b, 32, "%d", v); return QString(b); }
    static QString number(double v) { char b[64]; snprintf(b, 64, "%g", v); return QString(b); }

    std::vector<char32_t> toUcs4() const
    {
        std::vector<char32_t> r;
        for (size_t i = 0; i < u16.size(); ++i)
        {
            unsigned short hi = u16[i];
            if (hi >= 0xD800 && hi <= 0xDBFF && i + 1 < u16.size())
            {
                unsigned short lo = u16[i + 1];
                if (lo >= 0xDC00 && lo <= 0xDFFF)
                { r.push_back(0x10000u + ((char32_t)(hi - 0xD800) << 10) + (lo - 0xDC00)); ++i; continue; }
            }
            r.push_back(hi);
        }
        return r;
    }
    MockByteArray toUtf8() const
    {
        MockByteArray b;
        for (char32_t cp : toUcs4())
        {
            if (cp < 0x80) b.s += (char)cp;
            else if (cp < 0x800) { b.s += (char)(0xC0 | (cp >> 6)); b.s += (char)(0x80 | (cp & 0x3F)); }
            else if (cp < 0x10000) { b.s += (char)(0xE0 | (cp >> 12)); b.s += (char)(0x80 | ((cp >> 6) & 0x3F)); b.s += (char)(0x80 | (cp & 0x3F)); }
            else { b.s += (char)(0xF0 | (cp >> 18)); b.s += (char)(0x80 | ((cp >> 12) & 0x3F)); b.s += (char)(0x80 | ((cp >> 6) & 0x3F)); b.s += (char)(0x80 | (cp & 0x3F)); }
        }
        return b;
    }
    bool operator==(const QString& o) const { return u16 == o.u16; }
    bool operator!=(const QString& o) const { return !(*this == o); }
    bool operator==(const char* a)    const { return *this == QString(a); }
};
