// ARAB 2 — المعجم
#pragma once
#include "value.hpp"

namespace arab {
struct CompileError : std::runtime_error {
    int line; CompileError(const string& m, int l) : std::runtime_error(m), line(l) {}
};
enum class Tk { Name, Int, Float, Str, FStr, Kw, Sym, Newline, Indent, Dedent, End };
struct Token { Tk t; string s; int line; };

inline uint32_t decode(const string& s, size_t i, int& n) {
    unsigned char c = s[i];
    n = c < 0x80 ? 1 : (c >> 5) == 6 ? 2 : (c >> 4) == 14 ? 3 : (c >> 3) == 30 ? 4 : 0;
    if (!n || i + n > s.size()) throw std::runtime_error("ترميز UTF-8 غير صالح");
    uint32_t cp = n == 1 ? c : c & (0x7F >> n);
    for (int k = 1; k < n; ++k) { if ((s[i + k] & 0xC0) != 0x80) throw std::runtime_error("ترميز UTF-8 غير صالح"); cp = (cp << 6) | (s[i + k] & 0x3F); }
    return cp;
}
inline int digitOf(uint32_t c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 0x660 && c <= 0x669) return c - 0x660;
    if (c >= 0x6F0 && c <= 0x6F9) return c - 0x6F0;
    return -1;
}
inline bool bidiControl(uint32_t c) { return c == 0x200E || c == 0x200F || c == 0x61C || (c >= 0x202A && c <= 0x202E) || (c >= 0x2066 && c <= 0x2069); }
inline bool letter(uint32_t c) {
    if (c < 128) return std::isalpha((int)c) || c == '_';
    if (c == 0x60C || c == 0x61B || c == 0x61F || c == 0xAB || c == 0xBB || c == 0xA0 || bidiControl(c) || digitOf(c) >= 0) return false;
    if ((c >= 0x2000 && c <= 0x2BFF) || (c >= 0x660 && c <= 0x66D) || c == 0x6D4 || c >= 0x1F000) return false;
    return true;
}
// توحيد الهمزات المكتوبة كمحرفين (NFC للعربية)
inline string normalizeName(string s) {
    static const std::pair<const char*, const char*> map[] = {
        {"\u0627\u0654", "\u0623"}, {"\u0627\u0655", "\u0625"}, {"\u0627\u0653", "\u0622"}, {"\u0648\u0654", "\u0624"}, {"\u064A\u0654", "\u0626"}};
    for (auto& m : map) for (size_t p; (p = s.find(m.first)) != string::npos;) s.replace(p, std::strlen(m.first), m.second);
    return s;
}
inline bool isKeyword(const string& w) {
    static const char* k[] = {"دالة","أرجع","إذا","كان","وإلا","طالما","لكل","في","صنف","استورد","من","صحيح","خطأ","فارغ","توقف","تابع","حاول","التقط","و","أو","ليس","أس","اجعل","كرر","مرات","باسم","مكتبة","يرث","ارم","أخيرا","أنتج","ثابت","خارجي"};
    for (auto x : k) if (w == x) return true;
    return false;
}

inline std::vector<Token> lex(string src) {
    std::vector<Token> out; std::vector<int> levels{0};
    if (src.rfind("\xEF\xBB\xBF", 0) == 0) src.erase(0, 3);
    size_t i = 0; int line = 1, depth = 0; bool start = true;
    auto push = [&](Tk t, string s) { out.push_back({t, std::move(s), line}); };
    while (i < src.size()) {
        if (start && depth == 0) {
            int col = 0; size_t j = i;
            while (j < src.size() && (src[j] == ' ' || src[j] == '\t')) { col += src[j] == '\t' ? 4 - col % 4 : 1; ++j; }
            if (j >= src.size()) break;
            if (src[j] == '\n' || src[j] == '\r' || src[j] == '#') {
                while (j < src.size() && src[j] != '\n') ++j;
                i = j + 1; ++line; continue;
            }
            i = j; start = false;
            if (col > levels.back()) { levels.push_back(col); push(Tk::Indent, ""); }
            else {
                while (col < levels.back()) { levels.pop_back(); push(Tk::Dedent, ""); }
                if (col != levels.back()) throw CompileError("إزاحة غير متسقة (تحقق من المسافات البادئة)", line);
            }
        }
        char c = src[i];
        if (c == ' ' || c == '\t' || c == '\r') { ++i; continue; }
        if (c == '#') { while (i < src.size() && src[i] != '\n') ++i; continue; }
        if (c == '\n') { if (depth == 0) { push(Tk::Newline, "نهاية السطر"); start = true; } ++line; ++i; continue; }
        int n; uint32_t cp = decode(src, i, n);
        if (bidiControl(cp)) throw CompileError("محرف تحكم باتجاه النص خارج النصوص (قد يخفي شيفرة خبيثة)", line);
        if (cp == 0x60C) { push(Tk::Sym, ","); i += n; continue; }
        if (digitOf(cp) >= 0) {
            string num; bool dot = false;
            while (i < src.size()) {
                cp = decode(src, i, n);
                if (digitOf(cp) >= 0) num += char('0' + digitOf(cp));
                else if (cp == '.' || cp == 0x66B) { if (dot) throw CompileError("رقم غير صحيح", line); dot = true; num += '.'; }
                else if (cp == '_') {}
                else break;
                i += n;
            }
            push(dot ? Tk::Float : Tk::Int, num); continue;
        }
        bool formatted = cp == 0x645 && i + n < src.size() && (src[i + n] == '"' || src[i + n] == '\'');  // م"..."
        if (formatted) c = src[i += n];
        if (c == '"' || c == '\'') {
            string s; ++i; bool closed = false; int braces = 0; char inner = 0;
            while (i < src.size() && src[i] != '\n') {
                if (formatted && (src[i] == '{' || src[i] == '}') && !braces && i + 1 < src.size() && src[i + 1] == src[i]) { s += src[i]; s += src[i]; i += 2; continue; }
                if (formatted && braces) {  // تعبير داخل {} وقد يحوي نصوصاً بنفس علامة الاقتباس
                    char x = src[i];
                    if (inner) { if (x == '\\' && i + 1 < src.size()) s += src[i++]; else if (x == inner) inner = 0; }
                    else if (x == '"' || x == '\'') inner = x; else if (x == '{') ++braces; else if (x == '}') --braces;
                    s += src[i++]; continue;
                }
                if (formatted && src[i] == '{') { braces = 1; s += src[i++]; continue; }
                if (src[i] == c) { closed = true; ++i; break; }
                if (src[i] == '\\' && i + 1 < src.size()) { char e = src[i + 1]; s += e == 'n' ? '\n' : e == 't' ? '\t' : e == 'r' ? '\r' : e; i += 2; continue; }
                s += src[i++];
            }
            if (!closed) throw CompileError("نص غير مغلق: اقتباس مفقود", line);
            push(formatted ? Tk::FStr : Tk::Str, s); continue;
        }
        if (letter(cp)) {
            size_t j = i;
            while (j < src.size()) { cp = decode(src, j, n); if (!letter(cp) && digitOf(cp) < 0) break; j += n; }
            string w = normalizeName(src.substr(i, j - i)); i = j;
            push(isKeyword(w) ? Tk::Kw : Tk::Name, w); continue;
        }
        static const char* two[] = {"==","!=","<=",">=","**","+=","-=","*=","/=","//","->"};
        bool done = false;
        for (auto t : two) if (src.compare(i, 2, t) == 0) { push(Tk::Sym, t); i += 2; done = true; break; }
        if (done) continue;
        if (cp == 0x61F) { push(Tk::Sym, "?"); i += n; continue; }
        if (string("+-*/%()[]{},:.<>=!?").find(c) == string::npos) throw CompileError("رمز غير معروف: " + src.substr(i, n), line);
        if (c == '(' || c == '[' || c == '{') ++depth;
        if ((c == ')' || c == ']' || c == '}') && depth) --depth;
        push(Tk::Sym, string(1, c)); ++i;
    }
    if (!out.empty() && out.back().t != Tk::Newline) push(Tk::Newline, "نهاية السطر");
    while (levels.size() > 1) { levels.pop_back(); push(Tk::Dedent, ""); }
    push(Tk::End, "نهاية الملف");
    return out;
}
}
