// ARAB 2 — القيم والكائنات وجامع القمامة (mark & sweep)
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <functional>
#include <memory>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <vector>

namespace arab {
using std::string;
struct Obj; struct GC;
enum class T : uint8_t { Nil, Bool, Int, Float, Obj };
enum class K : uint8_t { Str, List, Dict, Func, Native, Class, Instance, Bound, Module, Env, Gen, Money, Iter, Future };

struct Value {
    T t = T::Nil;
    union { bool b; int64_t i; double f; Obj* o; };
    Value() : i(0) {}
    static Value B(bool v) { Value x; x.t = T::Bool; x.b = v; return x; }
    static Value I(int64_t v) { Value x; x.t = T::Int; x.i = v; return x; }
    static Value F(double v) { Value x; x.t = T::Float; x.f = v; return x; }
    static Value O(Obj* v) { Value x; x.t = T::Obj; x.o = v; return x; }
    bool is(K k) const;
    bool num() const { return t == T::Int || t == T::Float; }
    double d() const { return t == T::Int ? (double)i : f; }
};

struct Obj {
    K kind; bool mark = false; Obj* next = nullptr;
    explicit Obj(K k) : kind(k) {}
    virtual ~Obj() = default;
    virtual void trace(GC&) {}
    virtual size_t bytes() const { return 64; }
};
inline bool Value::is(K k) const { return t == T::Obj && o->kind == k; }

struct GC {
    Obj* all = nullptr; std::vector<Obj*> gray;
    size_t allocated = 0, threshold = 16u << 20, limit = 2048ull << 20, collections = 0;
    void add(Obj* o, size_t n) { o->next = all; all = o; allocated += n; }
    void visit(Obj* o) { if (o && !o->mark) { o->mark = true; gray.push_back(o); } }
    void visit(const Value& v) { if (v.t == T::Obj) visit(v.o); }
    void drain() { while (!gray.empty()) { Obj* o = gray.back(); gray.pop_back(); o->trace(*this); } }
    void sweep() {
        Obj** p = &all; size_t live = 0;
        while (*p) {
            Obj* o = *p;
            if (o->mark) { o->mark = false; live += o->bytes(); p = &o->next; }
            else { *p = o->next; delete o; }
        }
        allocated = live; threshold = std::max<size_t>(16u << 20, live * 2); ++collections;
    }
    ~GC() { while (all) { Obj* n = all->next; delete all; all = n; } }
};
// كومة معزولة لكل خيط. مؤشر لا كائن: هدم متغيرات الخيط ذات المُدمِّر يتلف الذاكرة في MinGW
extern thread_local GC* threadGc;
inline GC& currentGc() { if (!threadGc) threadGc = new GC; return *threadGc; }
inline void releaseGc() { delete threadGc; threadGc = nullptr; }  // يستدعيه كل خيط قبل انتهائه
#define gc (::arab::currentGc())
template <class X, class... A> X* make(A&&... a) { X* o = new X(std::forward<A>(a)...); gc.add(o, o->bytes()); return o; }

struct Str : Obj {
    string s; std::vector<size_t> off;
    explicit Str(string v) : Obj(K::Str), s(std::move(v)) {}
    size_t bytes() const override { return sizeof(Str) + s.capacity() + off.capacity() * sizeof(size_t); }
    const std::vector<size_t>& offsets() {
        if (off.empty()) { for (size_t i = 0; i < s.size(); ++i) if ((s[i] & 0xC0) != 0x80) off.push_back(i); off.push_back(s.size()); }
        return off;
    }
    int64_t length() { return (int64_t)offsets().size() - 1; }
    string at(int64_t i) { auto& o = offsets(); return s.substr(o[i], o[i + 1] - o[i]); }
};
struct List : Obj {
    std::vector<Value> v; string elem;  // قيد نوع العناصر إن وُجد
    List() : Obj(K::List) {}
    void trace(GC& g) override { for (auto& x : v) g.visit(x); }
    size_t bytes() const override { return sizeof(List) + v.capacity() * sizeof(Value); }
};
struct Dict : Obj {
    struct E { Value k, v; bool live; };
    std::vector<E> items; std::unordered_map<string, size_t> index; string keyType, valType;
    Dict() : Obj(K::Dict) {}
    static string key(const Value& k) {
        if (k.is(K::Str)) return "s" + static_cast<Str*>(k.o)->s;
        if (k.t == T::Int || k.t == T::Bool) return "i" + std::to_string(k.t == T::Int ? k.i : (int64_t)k.b);
        if (k.t == T::Float) { if (k.f == std::floor(k.f) && std::fabs(k.f) < 9e18) return "i" + std::to_string((int64_t)k.f); return "f" + std::to_string(k.f); }
        if (k.t == T::Nil) return "n";
        throw std::runtime_error("مفتاح القاموس يجب أن يكون نصاً أو عدداً أو منطقياً");
    }
    Value* find(const Value& k) { auto it = index.find(key(k)); return it == index.end() ? nullptr : &items[it->second].v; }
    void set(const Value& k, const Value& v) {
        auto s = key(k); auto it = index.find(s);
        if (it != index.end()) items[it->second].v = v;
        else { index.emplace(std::move(s), items.size()); items.push_back({k, v, true}); }
    }
    bool erase(const Value& k) {
        auto it = index.find(key(k)); if (it == index.end()) return false;
        items[it->second] = {Value(), Value(), false}; index.erase(it);
        if (items.size() > 32 && index.size() < items.size() / 2) {
            std::vector<E> n; for (auto& e : items) if (e.live) { index[key(e.k)] = n.size(); n.push_back(e); } items.swap(n);
        }
        return true;
    }
    size_t size() const { return index.size(); }
    void trace(GC& g) override { for (auto& e : items) { g.visit(e.k); g.visit(e.v); } }
    size_t bytes() const override { return sizeof(Dict) + items.capacity() * sizeof(E) + index.size() * 64; }
};
// مبلغ: عدد عشري ثابت الدقة (8 منازل) بلا أخطاء الفاصلة العائمة
struct Money : Obj {
    __int128 v;
    explicit Money(__int128 x) : Obj(K::Money), v(x) {}
};
struct Env : Obj {
    Env* parent; std::vector<Value> slots; std::vector<bool> set;
    Env(Env* p, size_t n) : Obj(K::Env), parent(p), slots(n), set(n, false) {}
    void trace(GC& g) override { g.visit(parent); for (auto& x : slots) g.visit(x); }
    size_t bytes() const override { return sizeof(Env) + slots.capacity() * sizeof(Value); }
};
}
