// AUI 1.0 لـ C++: صدّر دوالك بـ AUI_EXPORT("اسم", دالة). الأنواع: bool, int64, double, string, vector, map
#pragma once
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>

namespace aui {
struct Json {
    enum Kind { Null, Bool, Int, Float, String, Array, Object } kind = Null;
    bool b = false; long long i = 0; double f = 0; std::string s; std::vector<Json> a; std::map<std::string, Json> o;
    Json() = default;
    Json(bool v) : kind(Bool), b(v) {}
    Json(long long v) : kind(Int), i(v) {}
    Json(int v) : kind(Int), i(v) {}
    Json(double v) : kind(Float), f(v) {}
    Json(const std::string& v) : kind(String), s(v) {}
    Json(const char* v) : kind(String), s(v) {}
    template <class T> Json(const std::vector<T>& v) : kind(Array) { for (const auto& x : v) a.push_back(Json(x)); }
    template <class T> Json(const std::map<std::string, T>& v) : kind(Object) { for (const auto& x : v) o[x.first] = Json(x.second); }
};
inline const Json& untag(const Json& v, Json& tmp) {
    if (v.kind == Json::Object && v.o.count("$aui")) {
        const std::string& t = v.o.at("$aui").s;
        if (t == "int") { tmp = Json((long long)std::stoll(v.o.at("v").s)); return tmp; }
        if (t == "decimal") { tmp = Json(v.o.at("v").s); return tmp; }
    }
    return v;
}
template <class T> struct From;
template <> struct From<bool> { static bool get(const Json& v) { if (v.kind != Json::Bool) throw std::invalid_argument("bool"); return v.b; } };
template <> struct From<long long> { static long long get(const Json& j) { Json t; const Json& v = untag(j, t); if (v.kind != Json::Int) throw std::invalid_argument("integer"); return v.i; } };
template <> struct From<int> { static int get(const Json& j) { long long x = From<long long>::get(j); if (x > INT32_MAX || x < INT32_MIN) throw std::out_of_range("int"); return (int)x; } };
template <> struct From<double> { static double get(const Json& v) { if (v.kind == Json::Int) return (double)v.i; if (v.kind != Json::Float) throw std::invalid_argument("number"); return v.f; } };
template <> struct From<std::string> { static std::string get(const Json& j) { Json t; const Json& v = untag(j, t); if (v.kind != Json::String) throw std::invalid_argument("string"); return v.s; } };
template <class T> struct From<std::vector<T>> { static std::vector<T> get(const Json& v) { if (v.kind != Json::Array) throw std::invalid_argument("array"); std::vector<T> r; for (const auto& x : v.a) r.push_back(From<T>::get(x)); return r; } };

using Function = std::function<Json(const std::vector<Json>&)>;
inline std::map<std::string, Function>& registry() { static std::map<std::string, Function> r; return r; }
template <size_t...> struct Indices {};
template <size_t N, size_t... I> struct Make : Make<N - 1, N - 1, I...> {};
template <size_t... I> struct Make<0, I...> { using type = Indices<I...>; };
template <class R, class... A, size_t... I> Json apply(R (*f)(A...), const std::vector<Json>& args, Indices<I...>) { return Json(f(From<typename std::decay<A>::type>::get(args[I])...)); }
template <class R, class... A> bool add(const char* name, R (*f)(A...)) {
    registry()[name] = [f](const std::vector<Json>& args) { if (args.size() != sizeof...(A)) throw std::invalid_argument("argument count"); return apply(f, args, typename Make<sizeof...(A)>::type()); };
    return true;
}
}
#define AUI_JOIN2(a, b) a##b
#define AUI_JOIN(a, b) AUI_JOIN2(a, b)
#define AUI_EXPORT(name, function) static const bool AUI_JOIN(aui_export_, __LINE__) = aui::add(name, +function);
