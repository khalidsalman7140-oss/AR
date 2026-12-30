// ARAB 2 — المكتبة القياسية
#pragma once
#include <csignal>
#include "platform.hpp"
#include <ctime>
#include <filesystem>
#include <fstream>
#include <random>
#include <thread>
#include "vm.hpp"
#include "tls.hpp"
#include "crypto.hpp"

namespace arab {
namespace fs = std::filesystem;
inline fs::path U(const string& s) { return fs::u8path(s); }
inline string U8(const fs::path& p) { return p.u8string(); }
using Args = std::vector<Value>;
inline std::map<string, string> embedded;  // وحدات مضمنة في البرنامج المبني
inline std::mutex& printLock() { static std::mutex m; return m; }
// صلاحيات البرنامج: تُضبط من سطر الأوامر قبل التشغيل ولا تتغير بعده
struct Permissions { bool files = true, net = true, db = true, tasks = true, bridge = true; };
inline Permissions perms;
inline void require(bool ok, const char* what) { if (!ok) fail(string("صلاحية مرفوضة: ") + what + " (شغّل مع --اسمح=" + what + ")"); }

inline void arity(const Args& a, size_t lo, size_t hi, const char* n) {
    if (a.size() < lo || a.size() > hi) fail(string("عدد وسائط غير صحيح للدالة ") + n);
}
inline string& str(const Value& v) { if (!v.is(K::Str)) fail("المتوقع نص والمعطى " + typeName(v)); return static_cast<Str*>(v.o)->s; }
inline int64_t integer(const Value& v) { if (v.t == T::Int) return v.i; if (v.t == T::Bool) return v.b; fail("المتوقع عدد صحيح والمعطى " + typeName(v)); }
inline double number(const Value& v) { if (v.num()) return v.d(); if (v.is(K::Money)) return (double)static_cast<Money*>(v.o)->v / 1e8; fail("المتوقع عدد والمعطى " + typeName(v)); }
inline List* list(const Value& v) { if (!v.is(K::List)) fail("المتوقع قائمة والمعطى " + typeName(v)); return static_cast<List*>(v.o); }
inline Value newList(std::vector<Value> v) { auto l = make<List>(); l->v = std::move(v); gc.allocated += l->v.size() * sizeof(Value); return Value::O(l); }
inline string asciiDigits(const string& s) {
    string r; for (size_t i = 0; i < s.size();) { int n; uint32_t c = decode(s, i, n); int d = digitOf(c); if (d >= 0) r += char('0' + d); else if (c == 0x66B) r += '.'; else r.append(s, i, n); i += n; }
    size_t a = r.find_first_not_of(" \t\r\n"), b = r.find_last_not_of(" \t\r\n"); return a == string::npos ? "" : r.substr(a, b - a + 1);
}
inline Value parseNumber(const Value& v) {
    if (v.t == T::Int || v.t == T::Bool) return Value::I(integer(v));
    double d;
    if (v.t == T::Float) d = v.f;
    else if (v.is(K::Money)) d = number(v);
    else {
        string s = asciiDigits(str(v)); char* end = nullptr;
        if (!s.empty() && s.find_first_not_of("+-0123456789") == string::npos) {
            errno = 0; long long x = std::strtoll(s.c_str(), &end, 10); if (!*end && !errno) return Value::I(x);
        }
        d = std::strtod(s.c_str(), &end); if (s.empty() || *end) fail("لا يمكن تحويل نص إلى عدد");
    }
    if (!std::isfinite(d)) fail("لا يمكن تحويل قيمة غير محدودة إلى عدد");
    return d == std::floor(d) && std::fabs(d) < 9e18 ? Value::I((int64_t)d) : Value::F(d);
}
inline Value parseMoney(const Value& v) {
    if (v.t == T::Int || v.is(K::Money)) return money(toMoney(v));
    if (v.t == T::Float) fail("مبلغ() يأخذ نصاً أو عدداً صحيحاً حتى لا تضيع الدقة");
    string s = asciiDigits(str(v)); size_t i = 0; bool neg = false, any = false; __int128 whole = 0, frac = 0, unit = MONEY_SCALE;
    if (i < s.size() && (s[i] == '-' || s[i] == '+')) neg = s[i++] == '-';
    for (; i < s.size() && isdigit((unsigned char)s[i]); ++i) { any = true; whole = whole * 10 + (s[i] - '0'); if (whole > (__int128)1000000000000000000LL * 1000) fail("المبلغ أكبر من الحد"); }
    if (i < s.size() && s[i] == '.') for (++i; i < s.size() && isdigit((unsigned char)s[i]); ++i) { any = true; if (unit == 1) fail("المبلغ يقبل 8 منازل عشرية كحد أقصى"); unit /= 10; frac += (s[i] - '0') * unit; }
    if (!any || i != s.size()) fail("صيغة مبلغ غير صحيحة: " + s);
    __int128 r = whole * MONEY_SCALE + frac; return money(neg ? -r : r);
}
inline void sortValues(VM& vm, std::vector<Value>& v, const Value* key, bool reverse) {
    size_t mark = vm.temps.size(); std::vector<std::pair<Value, Value>> items;
    for (auto& x : v) { vm.temps.push_back(x); Value k = key ? vm.call(*key, {x}) : x; vm.temps.push_back(k); items.push_back({k, x}); }
    // فرز دمج مستقر
    std::stable_sort(items.begin(), items.end(), [&](auto& a, auto& b) { return reverse ? compare(b.first, a.first) < 0 : compare(a.first, b.first) < 0; });
    for (size_t i = 0; i < v.size(); ++i) v[i] = items[i].second;
    vm.temps.resize(mark);
}
// ---- دوال الأنواع المدمجة ----
inline std::pair<int64_t, int64_t> slice(Args& a, int64_t len) {
    arity(a, 1, 2, "شريحة");
    auto clamp = [len](int64_t i) { if (i < 0) i += len; return i < 0 ? 0 : i > len ? len : i; };
    int64_t x = clamp(integer(a[0])), y = a.size() > 1 ? clamp(integer(a[1])) : len; return {x, std::max(x, y)};
}
inline Value VM::method(const Value& self, const string& n) {
    auto bind = [&](NativeFn fn) { auto x = make<Native>(n, std::move(fn)); x->bound = self; return Value::O(x); };
    if (self.is(K::Str)) {
        Str* s = static_cast<Str*>(self.o);
        if (n == "طول") return bind([s](VM&, Args&) { return Value::I(s->length()); });
        if (n == "فك_ترميز") return bind([s](VM&, Args&) {  // %XX في الروابط
            string r; const string& x = s->s;
            for (size_t i = 0; i < x.size(); ++i) {
                if (x[i] == '%' && i + 2 < x.size() && isxdigit((unsigned char)x[i + 1]) && isxdigit((unsigned char)x[i + 2])) { r += (char)std::stoi(x.substr(i + 1, 2), nullptr, 16); i += 2; }
                else r += x[i];
            }
            for (size_t i = 0; i < r.size();) { int len; decode(r, i, len); i += len; }  // يرفض UTF-8 غير صالح
            return S(r); });
        if (n == "شريحة") return bind([s](VM&, Args& a) { auto r = slice(a, s->length()); auto& o = s->offsets(); return S(s->s.substr(o[r.first], o[r.second] - o[r.first])); });
        if (n == "افصل" || n == "split") return bind([s](VM&, Args& a) {
            std::vector<Value> out; string sep = a.empty() ? "" : str(a[0]);
            if (sep.empty()) { std::istringstream is(s->s); string w; while (is >> w) out.push_back(S(w)); }
            else { size_t p = 0, q; while ((q = s->s.find(sep, p)) != string::npos) { out.push_back(S(s->s.substr(p, q - p))); p = q + sep.size(); } out.push_back(S(s->s.substr(p))); }
            return newList(out); });
        if (n == "قص" || n == "strip") return bind([s](VM&, Args&) { auto a = s->s.find_first_not_of(" \t\r\n"), b = s->s.find_last_not_of(" \t\r\n"); return S(a == string::npos ? "" : s->s.substr(a, b - a + 1)); });
        if (n == "استبدل") return bind([s](VM&, Args& a) { arity(a, 2, 2, "استبدل"); string r = s->s, from = str(a[0]), to = str(a[1]); if (from.empty()) return S(r);
            for (size_t p = 0; (p = r.find(from, p)) != string::npos; p += to.size()) { r.replace(p, from.size(), to); if (r.size() > (256u << 20)) fail("النص أكبر من الحد"); } return S(r); });
        if (n == "يبدأ_ب") return bind([s](VM&, Args& a) { arity(a, 1, 1, "يبدأ_ب"); return Value::B(s->s.rfind(str(a[0]), 0) == 0); });
        if (n == "ينتهي_ب") return bind([s](VM&, Args& a) { arity(a, 1, 1, "ينتهي_ب"); string& x = str(a[0]); return Value::B(s->s.size() >= x.size() && !s->s.compare(s->s.size() - x.size(), x.size(), x)); });
        if (n == "يحتوي") return bind([s](VM&, Args& a) { arity(a, 1, 1, "يحتوي"); return Value::B(s->s.find(str(a[0])) != string::npos); });
        if (n == "صل" || n == "join") return bind([s](VM&, Args& a) { arity(a, 1, 1, "صل"); string r; bool first = true; for (auto& x : list(a[0])->v) { if (!first) r += s->s; first = false; r += show(x); } return S(r); });
    } else if (self.is(K::List)) {
        List* l = static_cast<List*>(self.o);
        if (n == "أضف" || n == "append") return bind([l](VM& vm, Args& a) { arity(a, 1, 1, "أضف"); if (l->v.size() >= 50000000) fail("القائمة أكبر من الحد"); vm.guardList(l, a[0]); l->v.push_back(a[0]); gc.allocated += sizeof(Value); return Value(); });
        if (n == "احذف_آخر" || n == "pop") return bind([l](VM&, Args&) { if (l->v.empty()) fail("القائمة فارغة"); Value v = l->v.back(); l->v.pop_back(); return v; });
        if (n == "احذف") return bind([l](VM&, Args& a) { arity(a, 1, 1, "احذف"); int64_t i = integer(a[0]); if (i < 0) i += l->v.size(); if (i < 0 || i >= (int64_t)l->v.size()) fail("فهرس غير صالح"); Value v = l->v[i]; l->v.erase(l->v.begin() + i); return v; });
        if (n == "طول") return bind([l](VM&, Args&) { return Value::I(l->v.size()); });
        if (n == "شريحة") return bind([l](VM&, Args& a) { auto r = slice(a, l->v.size()); return newList({l->v.begin() + r.first, l->v.begin() + r.second}); });
        if (n == "رتب") return bind([l](VM& vm, Args& a) { arity(a, 0, 2, "رتب"); auto copy = l->v; size_t m = vm.temps.size(); vm.temps.insert(vm.temps.end(), copy.begin(), copy.end());
            sortValues(vm, copy, a.size() && a[0].t != T::Nil ? &a[0] : nullptr, a.size() > 1 && truth(a[1])); l->v = copy; vm.temps.resize(m); return Value(); });
        if (n == "حول" || n == "رشح") return bind([l, n](VM& vm, Args& a) { arity(a, 1, 1, "حول/رشح"); auto out = make<List>(); Value result = Value::O(out); vm.temps.push_back(result);
            for (size_t i = 0; i < l->v.size(); ++i) { Value x = l->v[i]; vm.temps.push_back(x); Value r = vm.call(a[0], {x}); if (n == "حول") out->v.push_back(r); else if (truth(r)) out->v.push_back(x); vm.temps.pop_back(); }
            vm.temps.pop_back(); return result; });
        if (n == "اختزل") return bind([l](VM& vm, Args& a) { arity(a, 2, 2, "اختزل"); Value acc = a[1];
            for (size_t i = 0; i < l->v.size(); ++i) { vm.temps.push_back(acc); Value r = vm.call(a[0], {acc, l->v[i]}); vm.temps.pop_back(); acc = r; } return acc; });
    } else if (self.is(K::Dict)) {
        Dict* d = static_cast<Dict*>(self.o);
        if (n == "مفاتيح" || n == "keys") return bind([d](VM&, Args&) { std::vector<Value> r; for (auto& e : d->items) if (e.live) r.push_back(e.k); return newList(r); });
        if (n == "قيم" || n == "values") return bind([d](VM&, Args&) { std::vector<Value> r; for (auto& e : d->items) if (e.live) r.push_back(e.v); return newList(r); });
        if (n == "احصل" || n == "get") return bind([d](VM&, Args& a) { arity(a, 1, 2, "احصل"); Value* v = d->find(a[0]); return v ? *v : a.size() > 1 ? a[1] : Value(); });
        if (n == "يحتوي") return bind([d](VM&, Args& a) { arity(a, 1, 1, "يحتوي"); return Value::B(d->find(a[0]) != nullptr); });
        if (n == "احذف") return bind([d](VM&, Args& a) { arity(a, 1, 1, "احذف"); return Value::B(d->erase(a[0])); });
    } else if (self.is(K::Gen)) {
        Gen* g = static_cast<Gen*>(self.o);
        if (n == "التالي") return bind([g](VM& vm, Args&) { Value v; return vm.resume(g, v) ? v : Value(); });
        if (n == "انتهى") return bind([g](VM&, Args&) { return Value::B(g->done); });
    }
    fail(typeName(self) + " ليس فيه دالة \"" + n + "\"");
}
// ---- JSON ----
struct Json {
    const string& s; size_t p = 0; int depth = 0;
    void ws() { while (p < s.size() && std::isspace((unsigned char)s[p])) ++p; }
    char peek() { ws(); if (p >= s.size()) fail("JSON مبتور"); return s[p]; }
    static void utf8(string& o, uint32_t c) {
        if (c < 0x80) o += char(c); else if (c < 0x800) { o += char(0xC0 | c >> 6); o += char(0x80 | (c & 63)); }
        else if (c < 0x10000) { o += char(0xE0 | c >> 12); o += char(0x80 | ((c >> 6) & 63)); o += char(0x80 | (c & 63)); }
        else { o += char(0xF0 | c >> 18); o += char(0x80 | ((c >> 12) & 63)); o += char(0x80 | ((c >> 6) & 63)); o += char(0x80 | (c & 63)); }
    }
    uint32_t hex4() { if (p + 4 > s.size()) fail("JSON غير صالح"); uint32_t v = 0; for (int i = 0; i < 4; ++i) { char c = s[p++]; if (!isxdigit((unsigned char)c)) fail("JSON غير صالح"); v = v * 16 + (isdigit((unsigned char)c) ? c - '0' : (c | 32) - 'a' + 10); } return v; }
    string text() {
        if (peek() != '"') fail("JSON: المتوقع نص"); ++p; string o;
        while (p < s.size() && s[p] != '"') {
            if ((unsigned char)s[p] < 0x20) fail("JSON: محرف تحكم داخل نص");
            if (s[p] != '\\') { o += s[p++]; continue; }
            if (++p >= s.size()) break;
            char e = s[p++];
            if (e == 'u') { uint32_t c = hex4(); if (c >= 0xD800 && c < 0xDC00 && s.compare(p, 2, "\\u") == 0) { p += 2; uint32_t d = hex4(); c = 0x10000 + ((c - 0xD800) << 10) + (d - 0xDC00); } utf8(o, c); }
            else o += e == 'n' ? '\n' : e == 't' ? '\t' : e == 'r' ? '\r' : e == 'b' ? '\b' : e == 'f' ? '\f' : e;
        }
        if (p >= s.size()) fail("JSON: نص غير مغلق"); ++p; return o;
    }
    Value value() {
        if (++depth > 200) fail("JSON أعمق من الحد");
        char c = peek(); Value r;
        if (c == '{') { ++p; auto d = make<Dict>(); if (peek() == '}') ++p; else for (;;) { string k = text(); if (peek() != ':') fail("JSON: المتوقع :"); ++p; d->set(S(k), value()); char n = peek(); ++p; if (n == '}') break; if (n != ',') fail("JSON: المتوقع ,"); } r = Value::O(d); }
        else if (c == '[') { ++p; auto l = make<List>(); if (peek() == ']') ++p; else for (;;) { l->v.push_back(value()); char n = peek(); ++p; if (n == ']') break; if (n != ',') fail("JSON: المتوقع ,"); } r = Value::O(l); }
        else if (c == '"') r = S(text());
        else if (s.compare(p, 4, "true") == 0) { p += 4; r = Value::B(true); }
        else if (s.compare(p, 5, "false") == 0) { p += 5; r = Value::B(false); }
        else if (s.compare(p, 4, "null") == 0) p += 4;
        else { size_t q = p; while (q < s.size() && std::strchr("+-0123456789.eE", s[q]) && s[q]) ++q; if (q == p) fail("JSON غير صالح"); string num = s.substr(p, q - p); p = q;
            char* end; errno = 0; if (num.find_first_of(".eE") == string::npos) { long long i = std::strtoll(num.c_str(), &end, 10); if (!*end && !errno) { --depth; return Value::I(i); } }
            double d = std::strtod(num.c_str(), &end); if (*end || !std::isfinite(d)) fail("JSON: عدد غير صالح"); r = Value::F(d); }
        --depth; return r;
    }
};
inline Value fromJson(const string& s) { Json j{s}; Value v = j.value(); j.ws(); if (j.p != s.size()) fail("JSON: بيانات زائدة"); return v; }
inline string toJson(const Value& v, int depth = 0) {
    if (depth > 100) fail("JSON أعمق من الحد (أو بنية دائرية)");
    auto quote = [](const string& s) { string o = "\""; for (unsigned char c : s) { if (c == '"' || c == '\\') { o += '\\'; o += c; } else if (c == '\n') o += "\\n"; else if (c == '\r') o += "\\r"; else if (c == '\t') o += "\\t"; else if (c < 0x20) { char b[8]; std::snprintf(b, 8, "\\u%04x", c); o += b; } else o += c; } return o + "\""; };
    if (v.t == T::Nil) return "null"; if (v.t == T::Bool) return v.b ? "true" : "false"; if (v.t == T::Int) return std::to_string(v.i);
    if (v.t == T::Float) { if (!std::isfinite(v.f)) fail("لا يمثل JSON الأعداد غير المحدودة"); return floatText(v.f); }
    if (v.is(K::Str)) return quote(static_cast<Str*>(v.o)->s);
    if (v.is(K::Money)) return quote(show(v));
    string r; bool first = true;
    if (v.is(K::List)) { for (auto& x : list(v)->v) { r += (first ? "" : ", ") + toJson(x, depth + 1); first = false; } return "[" + r + "]"; }
    Dict* d = v.is(K::Dict) ? static_cast<Dict*>(v.o) : v.is(K::Instance) ? static_cast<Instance*>(v.o)->fields : nullptr;
    if (!d) fail("لا يمكن تحويل " + typeName(v) + " إلى JSON");
    for (auto& e : d->items) if (e.live) { r += (first ? "" : ", ") + quote(show(e.k)) + ": " + toJson(e.v, depth + 1); first = false; }
    return "{" + r + "}";
}
// ---- SQLite عبر المكتبة المشتركة ----
struct Sqlite {
    int (*open)(const char*, void**); int (*close)(void*); int (*prepare)(void*, const char*, int, void**, const char**);
    int (*step)(void*); int (*finalize)(void*); const char* (*errmsg)(void*);
    int (*bind_int64)(void*, int, long long); int (*bind_double)(void*, int, double); int (*bind_text)(void*, int, const char*, int, void (*)(void*)); int (*bind_null)(void*, int); int (*bind_count)(void*);
    int (*column_count)(void*); const char* (*column_name)(void*, int); int (*column_type)(void*, int);
    long long (*column_int64)(void*, int); double (*column_double)(void*, int); const unsigned char* (*column_text)(void*, int); int (*column_bytes)(void*, int);
    long long (*last_id)(void*);
    static Sqlite& get() {
        static Sqlite q = load(); return q;
    }
    static Sqlite load() {  // تهيئة آمنة بين الخيوط
        Sqlite q;
        void* h = os::openLibrary({"sqlite3.dll", "winsqlite3.dll", "libsqlite3.so.0", "libsqlite3.dylib"});
        if (!h) fail("مكتبة SQLite غير موجودة على هذا النظام");
        auto f = [&](auto& p, const char* n) { p = reinterpret_cast<std::decay_t<decltype(p)>>(os::symbol(h, n)); if (!p) fail(string("دالة SQLite مفقودة: ") + n); };
        f(q.open, "sqlite3_open"); f(q.close, "sqlite3_close"); f(q.prepare, "sqlite3_prepare_v2"); f(q.step, "sqlite3_step"); f(q.finalize, "sqlite3_finalize"); f(q.errmsg, "sqlite3_errmsg");
        f(q.bind_int64, "sqlite3_bind_int64"); f(q.bind_double, "sqlite3_bind_double"); f(q.bind_text, "sqlite3_bind_text"); f(q.bind_null, "sqlite3_bind_null"); f(q.bind_count, "sqlite3_bind_parameter_count");
        f(q.column_count, "sqlite3_column_count"); f(q.column_name, "sqlite3_column_name"); f(q.column_type, "sqlite3_column_type");
        f(q.column_int64, "sqlite3_column_int64"); f(q.column_double, "sqlite3_column_double"); f(q.column_text, "sqlite3_column_text"); f(q.column_bytes, "sqlite3_column_bytes"); f(q.last_id, "sqlite3_last_insert_rowid");
        return q;
    }
};
struct Db { void* h = nullptr; void close() { if (h) Sqlite::get().close(h); h = nullptr; } ~Db() { close(); } };
inline Value runSql(Db& db, const string& sql, const Value* params, bool rows) {
    if (!db.h) fail("قاعدة البيانات مغلقة");
    auto& q = Sqlite::get(); void* st = nullptr; const char* tail = nullptr;
    if (q.prepare(db.h, sql.c_str(), -1, &st, &tail) || !st) fail(string("SQL: ") + q.errmsg(db.h));
    std::unique_ptr<void, std::function<void(void*)>> guard(st, [&](void* s) { q.finalize(s); });
    if (tail && string(tail).find_first_not_of(" \t\r\n;") != string::npos) fail("SQL: جملة واحدة فقط في كل استدعاء");
    std::vector<Value> ps; if (params && params->t != T::Nil) ps = list(*params)->v;
    if ((int)ps.size() != q.bind_count(st)) fail("SQL: عدد المعاملات لا يطابق الاستعلام");
    for (int i = 0; i < (int)ps.size(); ++i) {
        const Value& v = ps[i]; int rc;
        if (v.t == T::Int) rc = q.bind_int64(st, i + 1, v.i); else if (v.t == T::Bool) rc = q.bind_int64(st, i + 1, v.b);
        else if (v.t == T::Float) rc = q.bind_double(st, i + 1, v.f); else if (v.t == T::Nil) rc = q.bind_null(st, i + 1);
        else { string s = v.is(K::Money) ? show(v) : str(v); rc = q.bind_text(st, i + 1, s.data(), (int)s.size(), reinterpret_cast<void (*)(void*)>(-1)); }
        if (rc) fail(string("SQL: ") + q.errmsg(db.h));
    }
    auto out = make<List>(); int rc;
    while ((rc = q.step(st)) == 100) {
        auto row = make<Dict>();
        for (int i = 0; i < q.column_count(st); ++i) {
            int t = q.column_type(st, i); Value v;
            if (t == 1) v = Value::I(q.column_int64(st, i)); else if (t == 2) v = Value::F(q.column_double(st, i));
            else if (t != 5) { auto p = (const char*)q.column_text(st, i); v = S(string(p ? p : "", q.column_bytes(st, i))); }
            row->set(S(q.column_name(st, i)), v);
        }
        out->v.push_back(Value::O(row)); if (out->v.size() > 1000000) fail("SQL: النتيجة أكبر من الحد");
    }
    if (rc != 101) fail(string("SQL: ") + q.errmsg(db.h));
    return rows ? Value::O(out) : Value::I(q.last_id(db.h));
}
// ---- الشبكات ----
inline bool sendAll(int fd, const string& d) { size_t n = 0; while (n < d.size()) { auto k = ::send(fd, d.data() + n, (int)std::min<size_t>(d.size() - n, 1 << 20), MSG_NOSIGNAL); if (k <= 0) return false; n += k; } return true; }
inline void timeouts(int fd, int sec) { os::socketTimeouts(fd, sec); }
inline int streamRead(Stream& s, char* b, int n) { return s.ssl ? OpenSSL::get().read(s.ssl, b, n) : (int)::recv(s.fd, b, n, 0); }
inline bool streamWrite(Stream& s, const string& d) {
    if (!s.ssl) return sendAll(s.fd, d);
    size_t n = 0; while (n < d.size()) { int k = OpenSSL::get().write(s.ssl, d.data() + n, (int)std::min<size_t>(d.size() - n, 65536)); if (k <= 0) return false; n += k; } return true;
}
struct HttpResponse { int code = 0; string head, body; };
inline HttpResponse httpCall(const string& method, const string& url, const string& body = "", const std::vector<std::pair<string, string>>& headers = {}) {
    bool tls = url.rfind("https://", 0) == 0;
    if (!tls && url.rfind("http://", 0) != 0) fail("الرابط يجب أن يبدأ بـ http:// أو https://");
    if (url.find_first_of("\r\n ") != string::npos) fail("رابط غير صالح");
    string rest = url.substr(tls ? 8 : 7); auto slash = rest.find('/'); string host = rest.substr(0, slash), path = slash == string::npos ? "/" : rest.substr(slash), port = tls ? "443" : "80";
    auto c = host.find(':'); if (c != string::npos) { port = host.substr(c + 1); host = host.substr(0, c); }
    for (auto& h : headers) if (h.first.find_first_of("\r\n: ") != string::npos || h.second.find_first_of("\r\n") != string::npos) fail("ترويسة غير صالحة");  // قبل أي اتصال
    addrinfo hints{}, *res = nullptr; hints.ai_socktype = SOCK_STREAM;
    if (getaddrinfo(host.c_str(), port.c_str(), &hints, &res)) fail("تعذر العثور على المضيف: " + host);
    { string encoded; for (unsigned char ch : path) if (ch >= 0x80) { char b[4]; std::snprintf(b, sizeof b, "%%%02X", ch); encoded += b; } else encoded += (char)ch; path.swap(encoded); }  // المسارات العربية
    TlsContext ctx; Stream s; s.fd = socket(res->ai_family, res->ai_socktype, res->ai_protocol); timeouts(s.fd, 20);
    int rc = connect(s.fd, res->ai_addr, res->ai_addrlen); freeaddrinfo(res);
    if (rc) fail("تعذر الاتصال بـ " + host);
    if (tls) { ctx.client(); s.attach(ctx, &host); }
    string request = method + " " + path + " HTTP/1.0\r\nHost: " + host + "\r\nUser-Agent: ARAB/2\r\nConnection: close\r\n";
    for (auto& h : headers) { request += h.first + ": " + h.second + "\r\n"; }
    if (!body.empty() || method == "POST" || method == "PUT" || method == "PATCH") request += "Content-Length: " + std::to_string(body.size()) + "\r\n";
    if (!streamWrite(s, request + "\r\n" + body)) fail("فشل إرسال الطلب");
    string r; char b[8192]; int n; while ((n = streamRead(s, b, sizeof b)) > 0) { r.append(b, n); if (r.size() > (32u << 20)) fail("الاستجابة أكبر من الحد"); }
    auto h = r.find("\r\n\r\n"); if (h == string::npos) fail("استجابة HTTP غير مكتملة");
    string head = r.substr(0, h); for (auto& ch : head) ch = std::tolower((unsigned char)ch);
    auto cl = head.find("content-length:"); if (cl != string::npos && r.size() - h - 4 < std::strtoull(head.c_str() + cl + 15, nullptr, 10)) fail("استجابة HTTP مبتورة");
    auto sp = r.find(' '); HttpResponse out; out.code = std::atoi(r.c_str() + sp + 1); out.head = r.substr(0, h); out.body = r.substr(h + 4); return out;
}
inline Value httpGet(const string& url) { auto r = httpCall("GET", url); if (r.code >= 300) fail("خطأ HTTP " + std::to_string(r.code)); return S(r.body); }
struct Request { string method, path, query, body, head; };
// 0 ناقص، 1 مكتمل، -1 مرفوض
inline int requestState(const string& r) {
    if (r.size() > (4u << 20)) return -1;
    auto head = r.find("\r\n\r\n"); if (head == string::npos) return r.size() > 65536 ? -1 : 0;
    string h = r.substr(0, head); for (auto& ch : h) ch = std::tolower((unsigned char)ch);
    if (h.find("transfer-encoding:") != string::npos) return -1;
    size_t len = 0; auto p = h.find("\r\ncontent-length:"); if (p != string::npos) { len = std::strtoull(h.c_str() + p + 17, nullptr, 10); if (h.find("\r\ncontent-length:", p + 1) != string::npos || len > (4u << 20)) return -1; }
    return r.size() >= head + 4 + len ? 1 : 0;
}
inline bool parseRequest(const string& r, Request& q) {
    if (requestState(r) != 1) return false;
    auto head = r.find("\r\n\r\n"), s1 = r.find(' '), s2 = s1 == string::npos ? s1 : r.find(' ', s1 + 1);
    if (s2 == string::npos || s2 > head) return false;
    q.method = r.substr(0, s1); q.path = r.substr(s1 + 1, s2 - s1 - 1); auto m = q.path.find('?'); if (m != string::npos) { q.query = q.path.substr(m + 1); q.path = q.path.substr(0, m); }
    q.head = r.substr(0, head); q.body = r.substr(head + 4); return true;
}
inline Value requestValue(const Request& q) {
    auto d = make<Dict>(); d->set(S("طريقة"), S(q.method)); d->set(S("مسار"), S(q.path)); d->set(S("استعلام"), S(q.query)); d->set(S("جسم"), S(q.body));
    auto h = make<Dict>(); std::istringstream lines(q.head); string line; std::getline(lines, line);
    while (std::getline(lines, line)) {
        auto colon = line.find(':'); if (colon == string::npos) continue;
        string name = line.substr(0, colon); for (auto& ch : name) ch = std::tolower((unsigned char)ch);
        size_t a = line.find_first_not_of(" \t", colon + 1), b = line.find_last_not_of(" \t\r");
        h->set(S(name), S(a == string::npos || b < a ? "" : line.substr(a, b - a + 1)));
    }
    d->set(S("ترويسات"), Value::O(h)); return Value::O(d);
}
inline void responseParts(const Value& r, int& code, string& type, string& body) {
    if (!r.is(K::Dict)) { body = show(r); return; }
    auto x = static_cast<Dict*>(r.o);
    if (auto v = x->find(S("رمز"))) code = (int)integer(*v);
    if (auto v = x->find(S("نوع"))) type = str(*v);
    if (type.find_first_of("\r\n") != string::npos) fail("نوع محتوى غير صالح");
    if (auto v = x->find(S("جسم"))) body = v->is(K::Str) ? str(*v) : toJson(*v);
}
inline string httpResponse(int code, const string& type, const string& body) {
    return "HTTP/1.1 " + std::to_string(code) + " OK\r\nContent-Type: " + type + "; charset=utf-8\r\nContent-Length: " + std::to_string(body.size()) + "\r\nConnection: close\r\n\r\n" + body;
}
// خادم متسلسل (HTTP أو HTTPS)؛ للتزامن استعمل أحداث.اخدم
inline Value serveLoop(VM& vm, int port, Value handler, int64_t maxReq, bool everywhere, TlsContext* tls) {
    Stream s; s.fd = socket(AF_INET, SOCK_STREAM, 0); os::reuseAddress(s.fd);
    sockaddr_in ad{}; ad.sin_family = AF_INET; ad.sin_port = htons(port); ad.sin_addr.s_addr = htonl(everywhere ? INADDR_ANY : INADDR_LOOPBACK);
    if (bind(s.fd, (sockaddr*)&ad, sizeof ad) || listen(s.fd, 64)) fail("تعذر فتح المنفذ " + std::to_string(port));
    std::cout << "الخادم يعمل على المنفذ " << port << std::endl;
    for (int64_t served = 0; maxReq < 0 || served < maxReq;) {
        Stream c; c.fd = accept(s.fd, nullptr, nullptr); if (c.fd < 0) continue; timeouts(c.fd, 10);
        if (tls) { c.attach(*tls, nullptr); if (OpenSSL::get().accept(c.ssl) != 1) continue; }  // مصافحة فاشلة لا تُحسب
        ++served;
        string raw; char b[4096]; int n, state = 0;
        while (!state && (n = streamRead(c, b, sizeof b)) > 0) { raw.append(b, n); state = requestState(raw); }
        int code = 200; string body, type = "text/plain"; Request q; size_t mark = vm.temps.size();
        if (!parseRequest(raw, q)) { code = 400; body = "طلب غير صالح"; }
        else try {
            Value req = requestValue(q); vm.temps.push_back(req);
            responseParts(vm.call(handler, {req}), code, type, body);
        } catch (ArabError& e) { std::cerr << "خطأ في معالجة الطلب (سطر " << e.line << "): " << e.msg << std::endl; code = 500; type = "text/plain"; body = "خطأ داخلي"; vm.didYield = false; }
        vm.temps.resize(mark);
        streamWrite(c, httpResponse(code, type, body));
    }
    return Value();
}
// ---- تثبيت المدمجات والوحدات ----
inline void def(Module* m, const string& n, NativeFn f) { m->vals[m->slot(n)] = Value::O(make<Native>(n, std::move(f))); }
inline void val(Module* m, const string& n, Value v) { m->vals[m->slot(n)] = v; }
inline std::mt19937_64& rng() { static thread_local std::mt19937_64 g(std::random_device{}()); return g; }
inline int64_t between(int64_t a, int64_t b) { if (a > b) fail("مدى عشوائي فارغ"); return std::uniform_int_distribution<int64_t>(a, b)(rng()); }
inline string readFile(const string& p) {
    std::ifstream f(U(p), std::ios::binary); if (!f || fs::is_directory(U(p))) fail("تعذر قراءة الملف: " + p);
    std::ostringstream s; s << f.rdbuf(); string r = s.str(); if (r.size() > (256u << 20)) fail("الملف أكبر من الحد"); return r;
}
inline Value writeFile(const string& p, const string& d, bool append) {
    std::ofstream f(U(p), std::ios::binary | (append ? std::ios::app : std::ios::trunc)); f << d; f.flush(); if (!f) fail("تعذر الكتابة: " + p); return Value::B(true);
}
void parallelModule(VM& vm, Module* m);  // parallel.hpp
void eventsModule(VM& vm, Module* m);  // async.hpp
void bridgeModule(VM& vm, Module* m);  // bridge.hpp
inline bool nativeModule(VM& vm, Module* m, const string& name) {
    auto f1 = [&](const char* n, double (*f)(double)) { def(m, n, [f, n](VM&, Args& a) { arity(a, 1, 1, n); double r = f(number(a[0])); if (std::isnan(r)) fail("قيمة خارج مجال الدالة"); return Value::F(r); }); };
    if (name == "الملفات") require(perms.files, "ملفات");
    if (name == "الشبكات") require(perms.net, "شبكة");
    if (name == "قواعد_البيانات") require(perms.db, "قواعد");
    if (name == "أحداث") { eventsModule(vm, m); return true; }
    if (name == "جسر") { require(perms.bridge, "جسر"); bridgeModule(vm, m); return true; }
    if (name == "أمان") {
        def(m, "بصمة", [](VM&, Args& a) { arity(a, 1, 1, "بصمة"); return S(sha256(str(a[0]))); });
        def(m, "رمز_عشوائي", [](VM&, Args& a) { arity(a, 0, 1, "رمز_عشوائي"); int64_t n = a.size() ? integer(a[0]) : 32; if (n < 1 || n > 1024) fail("طول الرمز من 1 إلى 1024 بايت"); return S(randomHex((size_t)n)); });
        def(m, "خلط_كلمة_السر", [](VM&, Args& a) { arity(a, 1, 1, "خلط_كلمة_السر"); string salt = randomHex(16); return S("pbkdf2$100000$" + salt + "$" + toHex(pbkdf2(str(a[0]), salt, 100000))); });
        def(m, "تحقق_كلمة_السر", [](VM&, Args& a) { arity(a, 2, 2, "تحقق_كلمة_السر"); std::stringstream s(str(a[1])); string kind, it, salt, hash; std::getline(s, kind, '$'); std::getline(s, it, '$'); std::getline(s, salt, '$'); std::getline(s, hash, '$');
            long n = std::atol(it.c_str()); if (kind != "pbkdf2" || n < 1000 || n > 5000000 || hash.empty()) return Value::B(false); return Value::B(sameSecret(toHex(pbkdf2(str(a[0]), salt, (int)n)), hash)); });
        return true;
    }
    if (name == "توازي") { require(perms.tasks, "توازي"); parallelModule(vm, m); return true; }
    if (name == "الرياضيات") {
        val(m, "باي", Value::F(3.14159265358979323846)); val(m, "هـ", Value::F(2.71828182845904523536));
        f1("جذر", std::sqrt); f1("جذر_تربيعي", std::sqrt); f1("جا", std::sin); f1("جتا", std::cos); f1("ظا", std::tan);
        def(m, "لو", [](VM&, Args& a) { arity(a, 1, 2, "لو"); double x = number(a[0]); if (x <= 0) fail("اللوغاريتم لعدد موجب فقط"); return Value::F(a.size() > 1 ? std::log(x) / std::log(number(a[1])) : std::log(x)); });
        def(m, "أس", [](VM& vm, Args& a) { arity(a, 2, 2, "أس"); return vm.binaryOp(Op::POW, a[0], a[1]); });
        def(m, "مطلق", [](VM&, Args& a) { arity(a, 1, 1, "مطلق"); if (a[0].t == T::Int) { if (a[0].i == INT64_MIN) fail("تجاوز"); return Value::I(std::llabs(a[0].i)); } if (a[0].is(K::Money)) { auto v = toMoney(a[0]); return money(v < 0 ? -v : v); } return Value::F(std::fabs(number(a[0]))); });
        def(m, "تقريب", [](VM&, Args& a) { arity(a, 1, 2, "تقريب"); if (a[0].t == T::Int) return a[0]; int64_t d = a.size() > 1 ? integer(a[1]) : 0;
            if (a[0].is(K::Money)) { if (d < 0 || d > 8) fail("منازل المبلغ من 0 إلى 8"); __int128 u = 1; for (int i = d; i < 8; ++i) u *= 10; return money(roundDiv(toMoney(a[0]), u) * u); }
            double k = std::pow(10.0, (double)d), r = std::nearbyint(number(a[0]) * k) / k; return a.size() > 1 ? Value::F(r) : parseNumber(Value::F(r)); });
        auto whole = [&](const char* n, double (*f)(double)) { def(m, n, [f, n](VM&, Args& a) { arity(a, 1, 1, n); if (a[0].t == T::Int) return a[0]; double r = f(number(a[0])); if (!(std::fabs(r) < 9e18)) fail("خارج النطاق"); return Value::I((int64_t)r); }); };
        whole("أرضية", std::floor); whole("سقف", std::ceil);
        for (bool mx : {false, true}) def(m, mx ? "أكبر" : "أصغر", [mx](VM&, Args& a) { auto& v = a.size() == 1 ? list(a[0])->v : a; if (v.empty()) fail("لا توجد عناصر"); Value b = v[0]; for (auto& x : v) if (mx ? compare(x, b) > 0 : compare(x, b) < 0) b = x; return b; });
        def(m, "جمع", [](VM& vm, Args& a) { Value s = Value::I(0); for (auto& x : a) s = vm.binaryOp(Op::ADD, s, x); return s; });
        def(m, "عشوائي", [](VM&, Args&) { return Value::F(std::uniform_real_distribution<double>(0, 1)(rng())); });
        def(m, "عشوائي_بين", [](VM&, Args& a) { arity(a, 2, 2, "عشوائي_بين"); return Value::I(between(integer(a[0]), integer(a[1]))); });
    } else if (name == "العشوائية") {
        def(m, "عشوائي", [](VM&, Args&) { return Value::F(std::uniform_real_distribution<double>(0, 1)(rng())); });
        def(m, "بين", [](VM&, Args& a) { arity(a, 2, 2, "بين"); return Value::I(between(integer(a[0]), integer(a[1]))); });
        def(m, "اختر", [](VM&, Args& a) { arity(a, 1, 1, "اختر"); auto& v = list(a[0])->v; if (v.empty()) fail("القائمة فارغة"); return v[between(0, v.size() - 1)]; });
        def(m, "خلط", [](VM&, Args& a) { arity(a, 1, 1, "خلط"); auto v = list(a[0])->v; std::shuffle(v.begin(), v.end(), rng()); return newList(v); });
        def(m, "عينة", [](VM&, Args& a) { arity(a, 2, 2, "عينة"); auto v = list(a[0])->v; int64_t n = integer(a[1]); if (n < 0 || n > (int64_t)v.size()) fail("حجم عينة غير صالح"); std::shuffle(v.begin(), v.end(), rng()); v.resize(n); return newList(v); });
    } else if (name == "الزمن") {
        def(m, "الآن", [](VM&, Args&) { return Value::F(std::chrono::duration<double>(std::chrono::system_clock::now().time_since_epoch()).count()); });
        def(m, "نم", [](VM&, Args& a) { arity(a, 1, 1, "نم"); double s = number(a[0]); if (s < 0 || s > 86400) fail("مدة غير صالحة"); std::this_thread::sleep_for(std::chrono::duration<double>(s)); return Value(); });
        auto fmt = [&](const char* n, const char* f) { def(m, n, [f](VM&, Args&) { char b[32]; std::time_t t = std::time(nullptr); std::tm tm{}; os::localTime(t, tm); std::strftime(b, sizeof b, f, &tm); return S(b); }); };
        fmt("تاريخ", "%Y-%m-%d"); fmt("وقت", "%H:%M:%S");
        def(m, "سنة", [](VM&, Args&) { std::time_t t = std::time(nullptr); std::tm tm{}; os::localTime(t, tm); return Value::I(tm.tm_year + 1900); });
    } else if (name == "الملفات") {
        def(m, "اقرأ", [](VM&, Args& a) { arity(a, 1, 1, "اقرأ"); return S(readFile(str(a[0]))); });
        def(m, "اكتب", [](VM&, Args& a) { arity(a, 2, 2, "اكتب"); return writeFile(str(a[0]), show(a[1]), false); });
        def(m, "أضف", [](VM&, Args& a) { arity(a, 2, 2, "أضف"); return writeFile(str(a[0]), show(a[1]), true); });
        def(m, "الأسطر", [](VM&, Args& a) { arity(a, 1, 1, "الأسطر"); std::istringstream s(readFile(str(a[0]))); string l; std::vector<Value> r; while (std::getline(s, l)) { if (!l.empty() && l.back() == '\r') l.pop_back(); r.push_back(S(l)); } return newList(r); });
        def(m, "أنشئ", [](VM&, Args& a) { arity(a, 1, 1, "أنشئ"); fs::path p = U(str(a[0])); if (p.filename().string().find('.') != string::npos) { if (p.has_parent_path()) fs::create_directories(p.parent_path()); writeFile(U8(p), "", true); } else fs::create_directories(p); return a[0]; });
        def(m, "أنشئ_مجلد", [](VM&, Args& a) { arity(a, 1, 1, "أنشئ_مجلد"); fs::create_directories(U(str(a[0]))); return a[0]; });
        def(m, "احذف", [](VM&, Args& a) { arity(a, 1, 1, "احذف"); if (!fs::remove_all(U(str(a[0])))) fail("المسار غير موجود"); return Value::B(true); });
        def(m, "قائمة", [](VM&, Args& a) { arity(a, 0, 1, "قائمة"); std::vector<string> n; for (auto& e : fs::directory_iterator(U(a.empty() ? "." : str(a[0])))) n.push_back(U8(e.path().filename())); std::sort(n.begin(), n.end()); std::vector<Value> r; for (auto& x : n) r.push_back(S(x)); return newList(r); });
        def(m, "موجود", [](VM&, Args& a) { arity(a, 1, 1, "موجود"); return Value::B(fs::exists(U(str(a[0])))); });
        def(m, "مجلد", [](VM&, Args& a) { arity(a, 1, 1, "مجلد"); return Value::B(fs::is_directory(U(str(a[0])))); });
        def(m, "انسخ", [](VM&, Args& a) { arity(a, 2, 2, "انسخ"); fs::copy_file(U(str(a[0])), U(str(a[1])), fs::copy_options::overwrite_existing); return a[1]; });
        def(m, "حجم", [](VM&, Args& a) { arity(a, 1, 1, "حجم"); return Value::I(fs::file_size(U(str(a[0])))); });
    } else if (name == "النصوص") {
        auto forward = [&](const char* n, const char* meth) { def(m, n, [meth, n](VM& vm, Args& a) { if (a.empty()) fail(string("وسيط مفقود: ") + n); Value self = S(show(a[0])); vm.temps.push_back(self); Value fn = vm.method(self, meth); Args rest(a.begin() + 1, a.end()); Value r = static_cast<Native*>(fn.o)->fn(vm, rest); vm.temps.pop_back(); return r; }); };
        forward("استبدل", "استبدل"); forward("يبدأ_ب", "يبدأ_ب"); forward("ينتهي_ب", "ينتهي_ب"); forward("قص", "قص"); forward("طول", "طول"); forward("يحتوي", "يحتوي");
        def(m, "فصل", [](VM& vm, Args& a) { arity(a, 1, 2, "فصل"); Value self = S(show(a[0])); vm.temps.push_back(self); Value fn = vm.method(self, "افصل"); Args r{a.size() > 1 ? a[1] : S(" ")}; vm.temps.push_back(r[0]); Value out = static_cast<Native*>(fn.o)->fn(vm, r); vm.temps.resize(vm.temps.size() - 2); return out; });
        def(m, "وصل", [](VM&, Args& a) { arity(a, 1, 2, "وصل"); string sep = a.size() > 1 ? str(a[1]) : " ", r; bool first = true; for (auto& x : list(a[0])->v) { if (!first) r += sep; first = false; r += show(x); } return S(r); });
        for (bool up : {true, false}) def(m, up ? "كبير" : "صغير", [up](VM&, Args& a) { arity(a, 1, 1, "كبير/صغير"); string s = show(a[0]); for (auto& c : s) if ((unsigned char)c < 128) c = up ? std::toupper(c) : std::tolower(c); return S(s); });
        def(m, "عكس", [](VM&, Args& a) { arity(a, 1, 1, "عكس"); Str t(show(a[0])); string r; for (int64_t i = t.length(); i--;) r += t.at(i); return S(r); });
        def(m, "تكرار", [](VM& vm, Args& a) { arity(a, 2, 2, "تكرار"); return vm.binaryOp(Op::MUL, a[0], a[1]); });
    } else if (name == "جيسون") {
        def(m, "حلل", [](VM&, Args& a) { arity(a, 1, 1, "حلل"); return fromJson(str(a[0])); });
        def(m, "نص", [](VM&, Args& a) { arity(a, 1, 1, "نص"); return S(toJson(a[0])); });
    } else if (name == "الشبكات") {
        def(m, "احصل", [](VM&, Args& a) { arity(a, 1, 1, "احصل"); return httpGet(str(a[0])); });
        def(m, "طلب", [](VM&, Args& a) {  // طلب(طريقة، رابط، جسم، ترويسات) -> {رمز، جسم، ترويسات}
            arity(a, 2, 4, "طلب"); string method = str(a[0]);
            if (method != "GET" && method != "POST" && method != "PUT" && method != "PATCH" && method != "DELETE" && method != "HEAD") fail("طريقة HTTP غير مدعومة: " + method);
            string body; std::vector<std::pair<string, string>> headers; bool typed = false;
            if (a.size() > 3 && a[3].t != T::Nil) { if (!a[3].is(K::Dict)) fail("الترويسات قاموس"); for (auto& e : static_cast<Dict*>(a[3].o)->items) if (e.live) { headers.push_back({str(e.k), show(e.v)}); string k = str(e.k); for (auto& c : k) c = std::tolower((unsigned char)c); typed |= k == "content-type"; } }
            if (a.size() > 2 && a[2].t != T::Nil) { if (a[2].is(K::Str)) body = str(a[2]); else { body = toJson(a[2]); if (!typed) headers.push_back({"Content-Type", "application/json"}); } }
            auto r = httpCall(method, str(a[1]), body, headers);
            auto h = make<Dict>(); std::istringstream lines(r.head); string line; std::getline(lines, line);
            while (std::getline(lines, line)) { auto c = line.find(':'); if (c == string::npos) continue; string k = line.substr(0, c); for (auto& ch : k) ch = std::tolower((unsigned char)ch); size_t x = line.find_first_not_of(' ', c + 1), y = line.find_last_not_of(" \r"); h->set(S(k), S(x == string::npos || y < x ? "" : line.substr(x, y - x + 1))); }
            auto d = make<Dict>(); d->set(S("رمز"), Value::I(r.code)); d->set(S("جسم"), S(r.body)); d->set(S("ترويسات"), Value::O(h)); return Value::O(d); });
        def(m, "جيسون_من_نص", [](VM&, Args& a) { arity(a, 1, 1, "جيسون_من_نص"); return fromJson(str(a[0])); });
        def(m, "نص_من_جيسون", [](VM&, Args& a) { arity(a, 1, 1, "نص_من_جيسون"); return S(toJson(a[0])); });
        def(m, "اخدم", [](VM& vm, Args& a) { arity(a, 2, 4, "اخدم"); return serveLoop(vm, (int)integer(a[0]), a[1], a.size() > 2 && a[2].t != T::Nil ? integer(a[2]) : -1, a.size() > 3 && str(a[3]) == "0.0.0.0", nullptr); });
        def(m, "اخدم_آمن", [](VM& vm, Args& a) { arity(a, 4, 5, "اخدم_آمن"); TlsContext ctx; ctx.server(str(a[2]), str(a[3])); return serveLoop(vm, (int)integer(a[0]), a[1], a.size() > 4 ? integer(a[4]) : -1, false, &ctx); });
    } else if (name == "قواعد_البيانات") {
        def(m, "اتصل", [](VM&, Args& a) {
            arity(a, 1, 1, "اتصل"); auto db = std::make_shared<Db>(); auto& q = Sqlite::get();
            if (q.open(str(a[0]).c_str(), &db->h)) fail("تعذر فتح قاعدة البيانات");
            auto o = make<Module>("قاعدة");
            def(o, "نفذ", [db](VM&, Args& a) { arity(a, 1, 2, "نفذ"); return runSql(*db, str(a[0]), a.size() > 1 ? &a[1] : nullptr, false); });
            def(o, "استعلم", [db](VM&, Args& a) { arity(a, 1, 2, "استعلم"); return runSql(*db, str(a[0]), a.size() > 1 ? &a[1] : nullptr, true); });
            def(o, "جدول", [db](VM&, Args& a) { arity(a, 2, 2, "جدول"); runSql(*db, "CREATE TABLE IF NOT EXISTS " + str(a[0]) + " (" + str(a[1]) + ")", nullptr, false); return Value::B(true); });
            def(o, "احفظ", [](VM&, Args&) { return Value(); });
            // معاملة(دالة): إما أن تنجح كل العمليات أو لا يبقى منها شيء
            def(o, "معاملة", [db](VM& vm, Args& a) {
                arity(a, 1, 1, "معاملة"); runSql(*db, "BEGIN IMMEDIATE", nullptr, false); Value r;
                try { r = vm.call(a[0], {}); vm.temps.push_back(r); runSql(*db, "COMMIT", nullptr, false); vm.temps.pop_back(); }
                catch (...) { try { runSql(*db, "ROLLBACK", nullptr, false); } catch (ArabError&) {} throw; }
                return r; });
            def(o, "أغلق", [db](VM&, Args&) { db->close(); return Value(); });
            return Value::O(o); });
    } else return false;
    return true;
}
inline void installBuiltins(VM& vm) {
    auto add = [&](const char* n, NativeFn f) { vm.builtins[n] = Value::O(make<Native>(n, std::move(f))); };
    add("اطبع", [](VM&, Args& a) { string r; for (size_t i = 0; i < a.size(); ++i) { if (i) r += ' '; r += show(a[i]); } std::lock_guard<std::mutex> lock(printLock()); std::cout << r << std::endl; return Value(); });
    add("اسأل", [](VM&, Args& a) { arity(a, 0, 1, "اسأل"); if (a.size()) std::cout << show(a[0]) << std::flush; string s; if (!std::getline(std::cin, s)) fail("انتهى الإدخال قبل استلام البيانات"); if (!s.empty() && s.back() == '\r') s.pop_back(); return S(s); });
    add("طول", [](VM&, Args& a) { arity(a, 1, 1, "طول"); if (a[0].is(K::Str)) return Value::I(static_cast<Str*>(a[0].o)->length()); if (a[0].is(K::List)) return Value::I(list(a[0])->v.size()); if (a[0].is(K::Dict)) return Value::I(static_cast<Dict*>(a[0].o)->size()); fail("لا يمكن حساب طول " + typeName(a[0])); });
    add("نوع", [](VM&, Args& a) { arity(a, 1, 1, "نوع"); return S(typeName(a[0])); });
    add("مدى", [](VM&, Args& a) { arity(a, 1, 3, "مدى"); int64_t x = 0, y = integer(a[0]), step = 1; if (a.size() > 1) { x = y; y = integer(a[1]); } if (a.size() > 2) step = integer(a[2]); if (!step) fail("خطوة المدى لا تكون صفراً");
        __int128 n = step > 0 ? ((__int128)y - x + step - 1) / step : ((__int128)x - y - step - 1) / -(__int128)step; if (n < 0) n = 0; if (n > 10000000) fail("المدى أكبر من الحد (10 ملايين)");
        std::vector<Value> v; v.reserve((size_t)n); for (int64_t i = 0; i < (int64_t)n; ++i) v.push_back(Value::I(x + i * step)); return newList(v); });
    add("قائمة", [](VM& vm, Args& a) { arity(a, 0, 1, "قائمة"); std::vector<Value> v; if (a.size()) {
        if (a[0].is(K::List)) v = list(a[0])->v; else if (a[0].is(K::Str)) { auto s = static_cast<Str*>(a[0].o); for (int64_t i = 0; i < s->length(); ++i) v.push_back(S(s->at(i))); }
        else if (a[0].is(K::Dict)) { for (auto& e : static_cast<Dict*>(a[0].o)->items) if (e.live) v.push_back(e.k); }
        else if (a[0].is(K::Gen)) { auto l = make<List>(); Value r = Value::O(l); vm.temps.push_back(r); Value x; while (vm.resume(static_cast<Gen*>(a[0].o), x)) { l->v.push_back(x); if (l->v.size() > 10000000) fail("المولد تجاوز الحد"); } vm.temps.pop_back(); return r; }
        else fail("لا يمكن تحويل " + typeName(a[0]) + " إلى قائمة"); } return newList(v); });
    add("نص", [](VM&, Args& a) { arity(a, 1, 1, "نص"); return S(show(a[0])); });
    add("عدد", [](VM&, Args& a) { arity(a, 1, 1, "عدد"); return parseNumber(a[0]); });
    add("صحيح", [](VM&, Args& a) { arity(a, 1, 1, "صحيح"); return Value::B(truth(a[0])); });
    add("مبلغ", [](VM&, Args& a) { arity(a, 1, 1, "مبلغ"); return parseMoney(a[0]); });
    add("فرز", [](VM& vm, Args& a) { arity(a, 1, 3, "فرز"); auto v = list(a[0])->v; size_t m = vm.temps.size(); vm.temps.insert(vm.temps.end(), v.begin(), v.end()); sortValues(vm, v, a.size() > 1 && a[1].t != T::Nil ? &a[1] : nullptr, a.size() > 2 && truth(a[2])); vm.temps.resize(m); return newList(v); });
    add("تأكد", [](VM&, Args& a) { arity(a, 1, 2, "تأكد"); if (!truth(a[0])) fail("فشل التأكيد" + (a.size() > 1 ? ": " + show(a[1]) : string())); return Value(); });
    add("وسائط_البرنامج", [](VM& vm, Args&) { std::vector<Value> r; for (auto& s : vm.argv) r.push_back(S(s)); return newList(r); });
    add("نداء_خارجي", [](VM&, Args&) -> Value { fail("نداء_خارجي خاص بمكتبات Python؛ شغّل البرنامج بالمحرك القديم (arab.py)"); });
}
inline Module* VM::load(const string& name, const string& fromDir) {
    auto cached = [&](const string& key) -> Module* { auto it = modules.find(key); return it == modules.end() ? nullptr : it->second; };
    if (auto m = cached("std:" + name)) return m;
    auto native = make<Module>(name);
    if (nativeModule(*this, native, name)) { modules["std:" + name] = native; return native; }
    string source, path;
    if (embedded.count(name)) { path = name + ".arab"; source = embedded[name]; }
    else {
        std::vector<string> dirs{fromDir}; if (!projectRoot.empty()) dirs.push_back(U8(U(projectRoot) / U("حزم") / U(name)));
        dirs.insert(dirs.end(), searchPath.begin(), searchPath.end());
        for (auto& d : dirs) { for (const char* ext : {".arab", ".يمن", ".خالد"}) { fs::path p = U(d) / U(name + ext); if (!fs::is_regular_file(p)) continue; string c = U8(fs::canonical(p)); if (mainFile == c) continue; path = c; break; } if (!path.empty()) break; }
        if (path.empty()) fail("المكتبة \"" + name + "\" غير موجودة (مكتبات Python متاحة في المحرك القديم فقط)");
    }
    if (loading.count(path)) fail("استيراد دائري: " + name);
    if (auto m = cached(path)) return m;
    if (source.empty() && !embedded.count(name)) source = readFile(path);
    auto m = make<Module>(name); m->path = path; modules[path] = m; loading.insert(path);
    try { execute(source, path, m); } catch (...) { loading.erase(path); modules.erase(path); throw; }
    loading.erase(path); return m;
}
inline std::set<string> builtinNames(VM& vm) { std::set<string> r; for (auto& b : vm.builtins) r.insert(b.first); return r; }
inline void VM::execute(const string& source, const string& file, Module* mod) {
    Proto* main;
    try { main = Compiler(prog, mod, builtinNames(*this)).compile(source, file); }
    catch (CompileError& c) { ArabError e; e.msg = c.what(); e.line = c.line; e.file = file; throw e; }
    catch (std::runtime_error& x) { ArabError e; e.msg = x.what(); e.file = file; throw e; }
    frames.reserve(3200);
    Value fn = Value::O(make<Func>(main, nullptr));
    call(fn, {});
}
}
