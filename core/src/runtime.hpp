// ARAB 2 — كائنات التشغيل
#pragma once
#include "value.hpp"

namespace arab {
struct VM; struct Proto; struct Class;
inline Value undefinedValue() { return Value::O(nullptr); }
inline bool undefined(const Value& v) { return v.t == T::Obj && !v.o; }

enum class Op : uint8_t { PUSHK, NIL, TRUE_, FALSE_, POP, DUP, DUP2,
    LOAD_G, STORE_G, LOAD_L, STORE_L, LOAD_E, STORE_E, LOAD_B,
    NEG, NOT_, ADD, SUB, MUL, DIV, IDIV, MOD, POW, EQ, NE, LT, LE, GT, GE, IN_OP,
    JMP, JF, JFK, JTK, JARG, CALL, RET, CLOSURE, LIST, DICT, INDEX, SETINDEX, GETATTR, SETATTR, INVOKE, SUPER,
    ITER, RANGE, CALLKW, SUPERGET, CONCAT, MATCH, INTERFACE, IMETHOD, IMPLEMENTS, AWAIT, NEXT, REPEAT, CLASS, METHOD, TRY, ENDTRY, THROW, YIELD, IMPORT, CHECK };
struct Ins { Op op; int32_t a, b, line; };

// نمط مترجم
struct CPat { int kind; Value lit; std::vector<std::shared_ptr<CPat>> items; std::vector<Value> keys; int rest = -1; };
struct Module : Obj {
    string name, path; std::vector<string> names; std::vector<Value> vals; std::unordered_map<string, int> index;
    explicit Module(string n) : Obj(K::Module), name(std::move(n)) {}
    int slot(const string& n) {
        auto it = index.find(n); if (it != index.end()) return it->second;
        int s = (int)vals.size(); index[n] = s; names.push_back(n); vals.push_back(undefinedValue()); return s;
    }
    Value* find(const string& n) { auto it = index.find(n); return it == index.end() || undefined(vals[it->second]) ? nullptr : &vals[it->second]; }
    void trace(GC& g) override { for (auto& v : vals) g.visit(v); }
};
struct Proto {
    string name, file; std::vector<Ins> code; std::vector<Value> consts; std::vector<Proto*> protos;
    std::vector<string> localNames; std::vector<std::shared_ptr<CPat>> patterns; bool isAsync = false;
    int nparams = 0, nreq = 0, nlocals = 0; bool captures = false, isGen = false; Module* mod = nullptr;
};
struct Func : Obj {
    Proto* p; Env* env; Class* owner = nullptr;
    Func(Proto* p, Env* e) : Obj(K::Func), p(p), env(e) {}
    void trace(GC& g) override;
};
using NativeFn = std::function<Value(VM&, std::vector<Value>&)>;
struct Native : Obj {
    string name; NativeFn fn; Value bound;
    Native(string n, NativeFn f) : Obj(K::Native), name(std::move(n)), fn(std::move(f)) {}
    void trace(GC& g) override { g.visit(bound); }
};
struct Class : Obj {
    string name; Class* parent; std::unordered_map<string, Value> methods; bool isInterface = false;
    std::vector<Class*> interfaces; std::vector<std::pair<string, int>> required;
    Class(string n, Class* p) : Obj(K::Class), name(std::move(n)), parent(p) {}
    Value* method(const string& n) { for (Class* c = this; c; c = c->parent) { auto it = c->methods.find(n); if (it != c->methods.end()) return &it->second; } return nullptr; }
    void trace(GC& g) override { g.visit(parent); for (auto& m : methods) g.visit(m.second); for (auto i : interfaces) g.visit(i); }
    bool implements(const string& n) const { for (const Class* c = this; c; c = c->parent) { if (c->name == n) return true; for (auto i : c->interfaces) if (i->name == n) return true; } return false; }
};
inline void Func::trace(GC& g) { g.visit(env); g.visit(owner); if (p) g.visit(p->mod); }
struct Instance : Obj {
    Class* cls; Dict* fields;
    Instance(Class* c, Dict* f) : Obj(K::Instance), cls(c), fields(f) {}
    void trace(GC& g) override { g.visit(cls); g.visit(fields); }
};
struct Bound : Obj {
    Value self; Func* fn;
    Bound(Value s, Func* f) : Obj(K::Bound), self(s), fn(f) {}
    void trace(GC& g) override { g.visit(self); g.visit(fn); }
};
struct Handler { size_t ip, depth; };
struct Gen : Obj {
    Func* fn; Env* env = nullptr; std::vector<Value> stack; std::vector<Handler> handlers; size_t ip = 0; int argc = 0; bool done = false, running = false;
    explicit Gen(Func* f) : Obj(K::Gen), fn(f) {}
    void trace(GC& g) override { g.visit(fn); g.visit(env); for (auto& v : stack) g.visit(v); }
};
struct ArabError;
struct Future : Obj {
    bool done = false, observed = false; Value result; std::shared_ptr<ArabError> error; Gen* coro = nullptr;
    std::vector<std::function<void()>> then; std::vector<Value> keep;
    Future() : Obj(K::Future) {}
    void trace(GC& g) override;
};
struct Iter : Obj {
    Value src; size_t i = 0; int64_t at = 0, step = 1, count = -1;
    explicit Iter(Value s) : Obj(K::Iter), src(s) {}
    void trace(GC& g) override { g.visit(src); }
};
struct ArabError { Value value; bool hasValue = false; string msg, file, trace; int line = 0; };
inline void Future::trace(GC& g) { g.visit(result); g.visit(coro); for (auto& v : keep) g.visit(v); if (error) g.visit(error->value); }
[[noreturn]] inline void fail(const string& m) { ArabError e; e.msg = m; throw e; }
inline Value S(const string& s) { return Value::O(make<Str>(s)); }
}
