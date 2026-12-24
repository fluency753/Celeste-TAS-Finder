// Minimal DOM JSON parser (fast enough for multi-MB simulator responses).
#pragma once
#include <string>
#include <vector>
#include <cstring>
#include <stdexcept>
#include <charconv>
#include <cstdlib>

struct JV {
    enum T : unsigned char { NUL, BOOL, NUM, STR, ARR, OBJ } t = NUL;
    bool b = false;
    double n = 0;
    std::string s;
    std::vector<JV> a;
    std::vector<std::pair<std::string, JV>> o;
    const JV *get(const char *k) const {
        for (auto &p : o)
            if (p.first == k)
                return &p.second;
        return nullptr;
    }
    const JV &operator[](const char *k) const {
        auto v = get(k);
        if (!v)
            throw std::runtime_error(std::string("json missing key ") + k);
        return *v;
    }
    const JV &operator[](int i) const { return a[(size_t)i]; }
    const JV &operator[](size_t i) const { return a.at(i); }
    size_t size() const { return t == ARR ? a.size() : o.size(); }
    bool isnull() const { return t == NUL; }
    double num() const { return t == BOOL ? (b ? 1 : 0) : n; }
};

struct JParser {
    const char *p;
    const char *e;
    JParser(const char *b, const char *en) : p(b), e(en) {}
    void ws() {
        while (p < e && (*p == ' ' || *p == '\n' || *p == '\r' || *p == '\t'))
            p++;
    }
    void str(std::string &out) {
        p++;  // "
        while (p < e && *p != '"') {
            if (*p == '\\') {
                p++;
                char c = *p++;
                switch (c) {
                case 'n':
                    out += '\n';
                    break;
                case 't':
                    out += '\t';
                    break;
                case 'r':
                    out += '\r';
                    break;
                case 'b':
                    out += '\b';
                    break;
                case 'f':
                    out += '\f';
                    break;
                case 'u': {
                    unsigned cp = strtoul(std::string(p, p + 4).c_str(), nullptr, 16);
                    p += 4;
                    if (cp < 0x80)
                        out += (char)cp;
                    else if (cp < 0x800) {
                        out += (char)(0xC0 | (cp >> 6));
                        out += (char)(0x80 | (cp & 63));
                    } else {
                        out += (char)(0xE0 | (cp >> 12));
                        out += (char)(0x80 | ((cp >> 6) & 63));
                        out += (char)(0x80 | (cp & 63));
                    }
                    break;
                }
                default:
                    out += c;
                }
            } else
                out += *p++;
        }
        p++;
    }
    void parse(JV &v) {
        ws();
        if (p >= e)
            throw std::runtime_error("json eof");
        char c = *p;
        if (c == '{') {
            v.t = JV::OBJ;
            p++;
            ws();
            if (*p == '}') {
                p++;
                return;
            }
            for (;;) {
                ws();
                std::string k;
                str(k);
                ws();
                p++;  // :
                v.o.emplace_back(std::move(k), JV());
                parse(v.o.back().second);
                ws();
                if (*p == ',') {
                    p++;
                    continue;
                }
                p++;
                break;
            }
        } else if (c == '[') {
            v.t = JV::ARR;
            p++;
            ws();
            if (*p == ']') {
                p++;
                return;
            }
            for (;;) {
                v.a.emplace_back();
                parse(v.a.back());
                ws();
                if (*p == ',') {
                    p++;
                    continue;
                }
                p++;
                break;
            }
        } else if (c == '"') {
            v.t = JV::STR;
            str(v.s);
        } else if (c == 't') {
            v.t = JV::BOOL;
            v.b = true;
            p += 4;
        } else if (c == 'f') {
            v.t = JV::BOOL;
            v.b = false;
            p += 5;
        } else if (c == 'n') {
            v.t = JV::NUL;
            p += 4;
        } else {
            v.t = JV::NUM;
            auto r = std::from_chars(p, e, v.n);
            if (r.ec != std::errc()) {
                // Infinity/NaN fallback
                char *q;
                v.n = strtod(p, &q);
                p = q;
            } else
                p = r.ptr;
        }
    }
};
inline JV jparse(const std::string &s) {
    JV v;
    JParser ps(s.data(), s.data() + s.size());
    ps.parse(v);
    return v;
}
inline std::string jesc(const std::string &s) {
    std::string o = "\"";
    for (char c : s) {
        if (c == '"' || c == '\\') {
            o += '\\';
            o += c;
        } else if (c == '\n')
            o += "\\n";
        else
            o += c;
    }
    return o + "\"";
}
