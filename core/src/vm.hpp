// ARAB 2 — الآلة الافتراضية
#pragma once
#include <chrono>
#include <cstdio>
#include <deque>
#include <map>
#include <iostream>
#include "compiler.hpp"

namespace arab {
inline string typeName(const Value& v) {
    switch (v.t) {
    case T::Nil: return "فارغ"; case T::Bool: return "منطقي"; case T::Int: case T::Float: return "عدد";
    default: break;
    }
    switch (v.o->kind) {
    case K::Str: return "نص"; case K::List: return "قائمة"; case K::Dict: return "قاموس"; case K::Money: return "مبلغ";
    case K::Func: case K::Native: case K::Bound: return "دالة"; case K::Class: return "صنف"; case K::Instance: return "كائن"; case K::Gen: return "مولد"; case K::Future: return "وعد";
    default: return "مكتبة";
    }
}
inline const __int128 MONEY_SCALE = 100000000;
inline string moneyText(__int128 v) {
    bool neg = v < 0; unsigned __int128 u = neg ? -(unsigned __int128)v : v;
    unsigned __int128 whole = u / 100000000u; unsigned frac = (unsigned)(u % 100000000u);
    string w; do { w += char('0' + (int)(whole % 10)); whole /= 10; } while (whole);
    std::reverse(w.begin(), w.end());
    char f[16]; std::snprintf(f, sizeof f, "%08u", frac); string fs = f;
    while (fs.size() > 2 && fs.back() == '0') fs.pop_back();
    return (neg ? "-" : "") + w + "." + fs;
}
inline string floatText(double d) {
    if (std::isnan(d)) return "nan";
    if (std::isinf(d)) return d < 0 ? "-inf" : "inf";
    char b[64];
    for (int pr = 1; pr <= 17; ++pr) { std::snprintf(b, sizeof b, "%.*e", pr - 1, d); if (std::strtod(b, nullptr) == d) break; }
    int ex = std::atoi(std::strchr(b, 'e') + 1);
    if (ex >= -4 && ex < 16) {
        for (int dec = 0; dec <= 20; ++dec) { std::snprintf(b, sizeof b, "%.*f", dec, d); if (std::strtod(b, nullptr) == d) break; }
        string s = b; if (s.find('.') == string::npos) s += ".0"; return s;
    }
    return b;
}
inline string show(const Value& v, bool quoted = false, std::vector<const Obj*>* seen = nullptr) {
    std::vector<const Obj*> local; if (!seen) seen = &local;
    switch (v.t) {
    case T::Nil: return "فارغ"; case T::Bool: return v.b ? "True" : "False"; case T::Int: return std::to_string(v.i); case T::Float: return floatText(v.f);
    default: break;
    }
    Obj* o = v.o;
    switch (o->kind) {
    case K::Str: {
        const string& s = static_cast<Str*>(o)->s; if (!quoted) return s;
        char q = s.find('\'') != string::npos && s.find('"') == string::npos ? '"' : '\'';
        string r(1, q); for (char c : s) { if (c == q || c == '\\') r += '\\', r += c; else if (c == '\n') r += "\\n"; else if (c == '\t') r += "\\t"; else r += c; } return r + q;
    }
    case K::Money: return moneyText(static_cast<Money*>(o)->v);
    case K::List: case K::Dict: {
        for (auto x : *seen) if (x == o) return o->kind == K::List ? "[...]" : "{...}";
        if (seen->size() > 100) fail("بنية متداخلة أعمق من حد العرض");
        seen->push_back(o); string r; bool first = true;
        if (o->kind == K::List) { r = "["; for (auto& x : static_cast<List*>(o)->v) { if (!first) r += ", "; first = false; r += show(x, true, seen); } r += "]"; }
        else { r = "{"; for (auto& e : static_cast<Dict*>(o)->items) if (e.live) { if (!first) r += ", "; first = false; r += show(e.k, true, seen) + ": " + show(e.v, true, seen); } r += "}"; }
        seen->pop_back(); return r;
    }
    case K::Func: return "<دالة " + static_cast<Func*>(o)->p->name + ">";
    case K::Native: return "<دالة " + static_cast<Native*>(o)->name + ">";
    case K::Bound: return "<دالة " + static_cast<Bound*>(o)->fn->p->name + ">";
    case K::Class: return (static_cast<Class*>(o)->isInterface ? "<واجهة " : "<صنف ") + static_cast<Class*>(o)->name + ">";
    case K::Instance: return "<كائن " + static_cast<Instance*>(o)->cls->name + ">";
    case K::Module: return "<مكتبة " + static_cast<Module*>(o)->name + ">";
    case K::Gen: return "<مولد>";
    case K::Future: return "<وعد>";
    default: return "<قيمة>";
    }
}
inline bool truth(const Value& v) {
    switch (v.t) {
    case T::Nil: return false; case T::Bool: return v.b; case T::Int: return v.i != 0; case T::Float: return v.f != 0;
    default: break;
    }
    if (v.is(K::Str)) return !static_cast<Str*>(v.o)->s.empty();
    if (v.is(K::List)) return !static_cast<List*>(v.o)->v.empty();
    if (v.is(K::Dict)) return static_cast<Dict*>(v.o)->size() != 0;
    if (v.is(K::Money)) return static_cast<Money*>(v.o)->v != 0;
    return true;
}
// ---- الحساب ----
inline __int128 toMoney(const Value& v) {
    if (v.is(K::Money)) return static_cast<Money*>(v.o)->v;
    if (v.t == T::Int) return (__int128)v.i * MONEY_SCALE;
    if (v.t == T::Float) fail("لا تُخلط المبالغ مع الأعداد العشرية؛ استعمل مبلغ(\"...\")");
    fail("المتوقع مبلغ أو عدد صحيح، والمعطى " + typeName(v));
}
inline __int128 roundDiv(__int128 a, __int128 b) {  // تقريب المصرفيين: النصف إلى الزوجي
    __int128 q = a / b, r = a % b; if (!r) return q;
    __int128 ar = r < 0 ? -r : r, ab = b < 0 ? -b : b;
    if (ar > ab - ar || (ar == ab - ar && (q & 1))) q += ((a < 0) != (b < 0)) ? -1 : 1;
    return q;
}
inline Value money(__int128 v) { return Value::O(make<Money>(v)); }
inline bool equal(const Value& a, const Value& b, int depth = 0) {
    if (depth > 100) fail("مقارنة أعمق من الحد");
    if (a.t == T::Int && b.t == T::Int) return a.i == b.i;
    if (a.num() && b.num()) return (long double)(a.t == T::Int ? (long double)a.i : (long double)a.f) == (b.t == T::Int ? (long double)b.i : (long double)b.f);
    if (a.is(K::Money) || b.is(K::Money)) {
        const Value& o = a.is(K::Money) ? b : a;
        return (o.is(K::Money) || o.t == T::Int) && toMoney(a) == toMoney(b);
    }
    if (a.t == T::Bool && b.num()) return (double)a.b == b.d();
    if (b.t == T::Bool && a.num()) return (double)b.b == a.d();
    if (a.t != b.t) return false;
    if (a.t == T::Nil) return true;
    if (a.t == T::Bool) return a.b == b.b;
    if (a.o->kind != b.o->kind) return false;
    if (a.o == b.o) return true;
    if (a.is(K::Str)) return static_cast<Str*>(a.o)->s == static_cast<Str*>(b.o)->s;
    if (a.is(K::List)) {
        auto &x = static_cast<List*>(a.o)->v, &y = static_cast<List*>(b.o)->v; if (x.size() != y.size()) return false;
        for (size_t i = 0; i < x.size(); ++i) if (!equal(x[i], y[i], depth + 1)) return false;
        return true;
    }
    if (a.is(K::Dict)) {
        auto x = static_cast<Dict*>(a.o), y = static_cast<Dict*>(b.o); if (x->size() != y->size()) return false;
        for (auto& e : x->items) if (e.live) { auto f = y->find(e.k); if (!f || !equal(e.v, *f, depth + 1)) return false; }
        return true;
    }
    return false;
}
inline int compare(const Value& a, const Value& b) {
    if (a.t == T::Int && b.t == T::Int) return (a.i > b.i) - (a.i < b.i);
    if (a.num() && b.num()) { long double x = a.t == T::Int ? (long double)a.i : a.f, y = b.t == T::Int ? (long double)b.i : b.f; return (x > y) - (x < y); }
    if (a.is(K::Str) && b.is(K::Str)) { int c = static_cast<Str*>(a.o)->s.compare(static_cast<Str*>(b.o)->s); return (c > 0) - (c < 0); }
    if (a.is(K::Money) || b.is(K::Money)) { auto x = toMoney(a), y = toMoney(b); return (x > y) - (x < y); }
    fail("لا يمكن المقارنة بين " + typeName(a) + " و " + typeName(b));
}

struct Frame { Func* fn; size_t ip, base; Env* env; Value self; int argc; Gen* gen; std::vector<Handler> handlers; bool ctor = false; };

struct Depth { int& n; ~Depth() { --n; } };
struct Ready { Future* task; Value send; std::shared_ptr<ArabError> error; };
struct Timer { std::shared_ptr<bool> cancelled; std::function<void()> fire; };
struct IoWait { int fd; short events; std::function<void()> fire; };
struct VM {
    std::function<void(VM&, const Ins&)> debug;  // المنقح
    std::deque<Ready> ready; std::multimap<std::chrono::steady_clock::time_point, Timer> timers; std::vector<IoWait> io;
    std::set<Future*> live; std::vector<Future*> failed; bool driving = false; std::shared_ptr<ArabError> pending;
    void spawn(Gen* g); void stepTask(); void drive(Future* until);  // async.hpp
    Program prog;
    std::vector<Value> stack, temps;
    std::vector<Frame> frames;
    std::unordered_map<string, Value> builtins;
    std::unordered_map<string, Module*> modules;  // المحمّلة
    std::set<string> loading;
    std::vector<string> searchPath;
    std::vector<string> argv;
    string projectRoot;
    string mainFile;  // لا يستورد الملف نفسه عند تطابق الاسم مع مكتبة
    Value yielded; bool didYield = false; int nesting = 0;

    void push(const Value& v) { if (stack.size() >= 1000000) fail("تجاوز حد المكدس"); stack.push_back(v); }
    Value pop() { Value v = stack.back(); stack.pop_back(); return v; }

    void collect() {
        for (auto& v : stack) gc.visit(v);
        for (auto& v : temps) gc.visit(v);
        for (auto& f : frames) { gc.visit(f.fn); gc.visit(f.env); gc.visit(f.self); gc.visit(f.gen); }
        for (auto& b : builtins) gc.visit(b.second);
        for (auto& m : modules) gc.visit(m.second);
        for (auto& r : ready) { gc.visit(r.task); gc.visit(r.send); if (r.error) gc.visit(r.error->value); }
        for (auto f : live) gc.visit(f); for (auto f : failed) gc.visit(f); if (pending) gc.visit(pending->value);
        for (auto& p : prog.protos) { gc.visit(p->mod); for (auto& c : p->consts) gc.visit(c); }
        gc.visit(yielded);
        gc.drain(); gc.sweep();
        if (gc.allocated > gc.limit) fail("استُنفدت ذاكرة البرنامج المسموحة");
    }
    Module* load(const string& name, const string& fromDir);  // في stdlib.hpp
    Value method(const Value& self, const string& name);      // دوال النصوص والقوائم والقواميس

    // استدعاء قيمة موجودة على المكدس تحت argc وسائط. يعيد true إن أُضيف إطار.
    bool callValue(int argc) {
        size_t at = stack.size() - argc - 1; Value f = stack[at];
        if (f.is(K::Func)) return enter(static_cast<Func*>(f.o), argc, Value());
        if (f.is(K::Bound)) {
            auto b = static_cast<Bound*>(f.o); Value self = b->self; Func* fn = b->fn;
            stack[at] = Value::O(fn); stack.insert(stack.begin() + at + 1, self); return enter(fn, argc + 1, Value());
        }
        if (f.is(K::Native)) {
            auto n = static_cast<Native*>(f.o);
            std::vector<Value> args(stack.begin() + at + 1, stack.end());
            size_t mark = temps.size(); temps.push_back(f); temps.insert(temps.end(), args.begin(), args.end());
            Value r = n->fn(*this, args);
            temps.resize(mark); stack.resize(at); push(r); return false;
        }
        if (f.is(K::Class)) {
            auto c = static_cast<Class*>(f.o);
            if (c->isInterface) fail("لا يمكن إنشاء كائن من واجهة: " + c->name);
            Value inst = Value::O(make<Instance>(c, make<Dict>()));
            Value* init = c->method("بناء");
            if (!init) { if (argc) fail("الصنف دون بناء لا يقبل معاملات"); stack[at] = inst; return false; }
            Func* fn = static_cast<Func*>(init->o);
            stack[at] = *init; stack.insert(stack.begin() + at + 1, inst);
            if (!enter(fn, argc + 1, inst)) { stack.back() = inst; return false; }
            frames.back().ctor = true; return true;
        }
        fail("لا يمكن نداء " + typeName(f));
    }
    bool enter(Func* fn, int argc, const Value& self) {
        Proto* p = fn->p;
        if (argc < p->nreq || argc > p->nparams)
           
            fail("الدالة \"" + p->name + "\" تتوقع " + std::to_string(p->nreq) + (p->nreq == p->nparams ? "" : " إلى " + std::to_string(p->nparams)) + " معاملًا وتم تمرير " + std::to_string(argc));
        if (frames.size() >= 3000) fail("تجاوز حد عمق النداءات (3000) — تحقق من الاستدعاء الذاتي");
        size_t base = stack.size() - argc;
        for (int i = 0; i < p->nreq; ++i) if (undefined(stack[base + i])) fail("المعامل \"" + p->localNames[i] + "\" مفقود في نداء " + p->name);
        for (int i = argc; i < p->nlocals; ++i) push(undefinedValue());
        Env* env = fn->env;
        if (p->captures) {
            env = make<Env>(fn->env, p->nlocals);
            for (int i = 0; i < p->nlocals; ++i) env->slots[i] = stack[base + i];
            stack.resize(base);
        }
        Value me = p->nparams && argc ? (p->captures ? env->slots[0] : stack[base]) : self;
        if (p->isGen) {
            Gen* g = make<Gen>(fn); g->env = env; g->argc = argc;
            g->stack.assign(stack.begin() + base, stack.end());
            stack.resize(base - 1);
            if (p->isAsync) { temps.push_back(Value::O(g)); spawn(g); temps.pop_back(); } else push(Value::O(g));
            return false;
        }
        frames.emplace_back(Frame{fn, 0, base, env, me, argc, nullptr, {}});
        return true;
    }
    // الوسائط المسماة: يعيد ترتيبها حسب معاملات الدالة
    void callNamed(int argc, List* names) {
        size_t at = stack.size() - argc - 1; Value f = stack[at]; Func* fn = nullptr; int skip = 0;
        if (f.is(K::Func)) fn = static_cast<Func*>(f.o);
        else if (f.is(K::Bound)) { fn = static_cast<Bound*>(f.o)->fn; skip = 1; }
        else if (f.is(K::Class)) { if (Value* m = static_cast<Class*>(f.o)->method("بناء")) { fn = static_cast<Func*>(m->o); skip = 1; } }
        if (!fn) fail("الوسائط المسماة متاحة للدوال المعرّفة بلغة عرب فقط");
        Proto* p = fn->p; int params = p->nparams - skip, positional = argc - (int)names->v.size();
        if (positional > params) fail("وسائط موضعية أكثر من معاملات " + p->name);
        std::vector<Value> ordered(params, undefinedValue());
        for (int i = 0; i < positional; ++i) ordered[i] = stack[at + 1 + i];
        for (size_t k = 0; k < names->v.size(); ++k) {
            const string& n = static_cast<Str*>(names->v[k].o)->s; int slot = -1;
            for (int i = 0; i < params; ++i) if (p->localNames[i + skip] == n) slot = i;
            if (slot < 0) fail("الدالة " + p->name + " ليس فيها معامل باسم \"" + n + "\"");
            if (!undefined(ordered[slot])) fail("الوسيط \"" + n + "\" مُرر مرتين");
            ordered[slot] = stack[at + 1 + positional + k];
        }
        stack.resize(at + 1); for (auto& v : ordered) push(v);
        callValue(params);
    }
    bool match(const CPat& pt, const Value& v, std::vector<Value>& classes, size_t& nextClass, std::vector<Value>& out, int depth = 0) {
        if (depth > 200) fail("نمط أعمق من الحد");
        switch (pt.kind) {
        case Pat::Any: return true;
        case Pat::Capture: out.push_back(v); return true;
        case Pat::Lit:  // القيم المنطقية لا تطابق الأعداد
            return (v.t == T::Bool) == (pt.lit.t == T::Bool) && equal(v, pt.lit);
        case Pat::Or: for (auto& i : pt.items) if (match(*i, v, classes, nextClass, out, depth + 1)) return true; return false;
        case Pat::List: {
            if (!v.is(K::List)) return false;
            auto& x = static_cast<List*>(v.o)->v; size_t n = pt.items.size();
            if (pt.rest < 0 ? x.size() != n : x.size() < n - 1) return false;
            size_t restLen = pt.rest < 0 ? 0 : x.size() - (n - 1), j = 0;
            for (size_t i = 0; i < n; ++i) {
                if ((int)i == pt.rest) { auto l = make<List>(); l->v.assign(x.begin() + j, x.begin() + j + restLen); if (pt.items[i]->kind == Pat::Capture) out.push_back(Value::O(l)); j += restLen; }
                else if (!match(*pt.items[i], x[j++], classes, nextClass, out, depth + 1)) return false;
            }
            return true;
        }
        case Pat::Dict: {
            if (!v.is(K::Dict)) return false;
            for (size_t i = 0; i < pt.items.size(); ++i) { Value* x = static_cast<Dict*>(v.o)->find(pt.keys[i]); if (!x || !match(*pt.items[i], *x, classes, nextClass, out, depth + 1)) return false; }
            return true;
        }
        default: {
            Value cls = classes[nextClass++]; if (!cls.is(K::Class)) fail("نمط الصنف يتطلب صنفاً");
            if (!v.is(K::Instance) || !static_cast<Instance*>(v.o)->cls->implements(static_cast<Class*>(cls.o)->name)) return false;
            for (size_t i = 0; i < pt.items.size(); ++i) { Value* x = static_cast<Instance*>(v.o)->fields->find(pt.keys[i]); if (!x || !match(*pt.items[i], *x, classes, nextClass, out, depth + 1)) return false; }
            return true;
        }
        }
    }
    void guardList(List* l, const Value& v) { if (!l->elem.empty()) checkType(v, l->elem, "عنصر القائمة"); }
    void guardDict(Dict* d, const Value& k, const Value& v) { if (!d->keyType.empty()) checkType(k, d->keyType, "مفتاح القاموس"); if (!d->valType.empty()) checkType(v, d->valType, "قيمة القاموس"); }

    // استدعاء من داخل دالة أصلية (ترتيب، رشح، خادم الويب...)
    Value call(const Value& f, const std::vector<Value>& args) {
        if (nesting >= 200) fail("تداخل الاستدعاءات العكسية أعمق من الحد");
        ++nesting; Depth guard{nesting};
        push(f); for (auto& a : args) push(a);
        size_t depth = frames.size();
        if (callValue((int)args.size())) run(depth);
        return pop();
    }
    bool resume(Gen* g, Value& out, const Value* send = nullptr, ArabError* error = nullptr) {
        if (g->done) return false;
        if (g->running) fail("المولد قيد التنفيذ");
        if (nesting >= 200) fail("تداخل المولدات أعمق من الحد");
        ++nesting; Depth guard{nesting};
        size_t depth = frames.size();
        push(Value::O(g));
        size_t base = stack.size();
        for (auto& v : g->stack) push(v);
        frames.push_back({g->fn, g->ip, base, g->env, Value(), g->argc, g, g->handlers});
        if (!g->stack.empty() && !g->fn->p->captures) frames.back().self = g->stack[0];
        g->running = true;
        if (g->fn->p->isAsync && g->ip) { push(send ? *send : Value()); if (error) pending = std::make_shared<ArabError>(*error); }
        try { run(depth); } catch (...) { g->running = false; g->done = true; throw; }
        g->running = false;
        Value r = pop();  // قيمة أنتج أو أرجع
        if (didYield) { didYield = false; out = r; return true; }
        g->done = true; g->stack.clear(); out = r; return false;
    }
    Value binaryOp(Op op, const Value& a, const Value& b);
    // القوائم والقواميس المصرّح بنوعها تُقيَّد: كل تعديل لاحق يُفحص
    void checkType(const Value& v, string type, const string& what, int depth = 0) {
        if (depth > 100) fail("نوع أو بنية أعمق من الحد");
        if (!type.empty() && type.back() == '?') { if (v.t == T::Nil) return; type.pop_back(); }
        std::vector<string> args; auto open = type.find('[');
        if (open != string::npos) {
            int level = 0; string cur;
            for (size_t i = open + 1; i + 1 < type.size(); ++i) { char c = type[i]; if (c == '[') ++level; if (c == ']') --level; if (c == ',' && !level) { args.push_back(cur); cur.clear(); } else cur += c; }
            args.push_back(cur); type.resize(open);
        }
        bool ok;
        if (type == "أي") ok = true;
        else if (type == "عدد") ok = v.num();
        else if (type == "عدد_صحيح") ok = v.t == T::Int;
        else if (type == "عدد_عشري") ok = v.t == T::Float;
        else if (v.is(K::Instance)) ok = type == "كائن" || static_cast<Instance*>(v.o)->cls->implements(type);
        else ok = typeName(v) == type;
        if (!ok) fail("خطأ أنواع: " + what + " يجب أن يكون " + type + " وليس " + (v.is(K::Instance) ? static_cast<Instance*>(v.o)->cls->name : typeName(v)));
        if (args.empty()) return;
        auto conflict = [&](const string& have, const string& want) { if (!have.empty() && have != want) fail("خطأ أنواع: " + what + " مقيَّد مسبقاً بالنوع " + have + " وليس " + want); };
        if (v.is(K::List) && args.size() == 1) {
            auto l = static_cast<List*>(v.o); if (args[0] == "أي" || l->elem == args[0]) return;
            conflict(l->elem, args[0]);
            for (auto& x : l->v) checkType(x, args[0], "عنصر " + what, depth + 1);
            l->elem = args[0];
        } else if (v.is(K::Dict) && args.size() == 2) {
            auto d = static_cast<Dict*>(v.o); string kt = args[0] == "أي" ? "" : args[0], vt = args[1] == "أي" ? "" : args[1];
            if ((kt.empty() || d->keyType == kt) && (vt.empty() || d->valType == vt)) return;
            if (!kt.empty()) conflict(d->keyType, kt); if (!vt.empty()) conflict(d->valType, vt);
            for (auto& e : d->items) if (e.live) { if (!kt.empty()) checkType(e.k, kt, "مفتاح " + what, depth + 1); if (!vt.empty()) checkType(e.v, vt, "قيمة " + what, depth + 1); }
            if (!kt.empty()) d->keyType = kt; if (!vt.empty()) d->valType = vt;
        } else fail("عدد وسائط النوع غير صحيح في " + type);
    }
    void step(Frame& f, const Ins& in);
    void run(size_t stopDepth);
    void execute(const string& source, const string& file, Module* mod);
    void settleAll() {  // يكمل المهام المعلقة ويبلّغ عن فشل لم ينتظره أحد
        drive(nullptr);
        for (auto f : failed) if (!f->observed && f->error) throw *f->error;
    }
};

inline Value VM::binaryOp(Op op, const Value& a, const Value& b) {
    static const char* names[] = {"+", "-", "*", "/", "//", "%", "أس"};
    if (op == Op::EQ) return Value::B(equal(a, b));
    if (op == Op::NE) return Value::B(!equal(a, b));
    if (op >= Op::LT && op <= Op::GE) {
        int c = compare(a, b);
        if ((a.t == T::Float && std::isnan(a.f)) || (b.t == T::Float && std::isnan(b.f))) return Value::B(false);
        return Value::B(op == Op::LT ? c < 0 : op == Op::LE ? c <= 0 : op == Op::GT ? c > 0 : c >= 0);
    }
    if (op == Op::IN_OP) {
        if (b.is(K::Str) && a.is(K::Str)) return Value::B(static_cast<Str*>(b.o)->s.find(static_cast<Str*>(a.o)->s) != string::npos);
        if (b.is(K::List)) { for (auto& x : static_cast<List*>(b.o)->v) if (equal(a, x)) return Value::B(true); return Value::B(false); }
        if (b.is(K::Dict)) return Value::B(static_cast<Dict*>(b.o)->find(a) != nullptr);
        fail("\"في\" تتطلب نصاً أو قائمة أو قاموساً");
    }
    auto bad = [&]() { fail(string("عملية \"") + names[(int)op - (int)Op::ADD] + "\" غير صالحة بين " + typeName(a) + " و " + typeName(b)); };
    Value x = a.t == T::Bool ? Value::I(a.b) : a, y = b.t == T::Bool ? Value::I(b.b) : b;
    if (x.t == T::Int && y.t == T::Int) {
        int64_t r = 0;
        switch (op) {
        case Op::ADD: if (__builtin_add_overflow(x.i, y.i, &r)) break; return Value::I(r);
        case Op::SUB: if (__builtin_sub_overflow(x.i, y.i, &r)) break; return Value::I(r);
        case Op::MUL: if (__builtin_mul_overflow(x.i, y.i, &r)) break; return Value::I(r);
        case Op::DIV: if (!y.i) fail("قسمة على صفر"); return Value::F((double)x.i / (double)y.i);
        case Op::IDIV: if (!y.i) fail("قسمة على صفر"); if (x.i == INT64_MIN && y.i == -1) break; r = x.i / y.i; if ((x.i % y.i) && ((x.i < 0) != (y.i < 0))) --r; return Value::I(r);
        case Op::MOD: if (!y.i) fail("قسمة على صفر"); if (y.i == -1) return Value::I(0); r = x.i % y.i; if (r && ((r < 0) != (y.i < 0))) r += y.i; return Value::I(r);
        case Op::POW: {
            if (y.i < 0) return Value::F(std::pow((double)x.i, (double)y.i));
            int64_t base = x.i, e = y.i; r = 1;
            while (e) { if ((e & 1) && __builtin_mul_overflow(r, base, &r)) goto overflow; e >>= 1; if (e && __builtin_mul_overflow(base, base, &base)) goto overflow; }
            return Value::I(r);
        }
        default: break;
        }
    overflow:
        fail("تجاوز نطاق العدد الصحيح (64 بت)");
    }
    if (x.num() && y.num()) {
        double m = x.d(), n = y.d(), r = 0;
        if ((op == Op::DIV || op == Op::MOD || op == Op::IDIV) && n == 0) fail("قسمة على صفر");
        switch (op) {
        case Op::ADD: r = m + n; break; case Op::SUB: r = m - n; break; case Op::MUL: r = m * n; break; case Op::DIV: r = m / n; break;
        case Op::IDIV: r = std::floor(m / n); break;
        case Op::MOD: r = std::fmod(m, n); if (r && ((r < 0) != (n < 0))) r += n; break;
        default: r = std::pow(m, n);
        }
        return Value::F(r);
    }
    if (x.is(K::Money) || y.is(K::Money)) {
        __int128 m = toMoney(x), n = toMoney(y), r = 0;
        switch (op) {
        case Op::ADD: if (__builtin_add_overflow(m, n, &r)) fail("تجاوز نطاق المبلغ"); break;
        case Op::SUB: if (__builtin_sub_overflow(m, n, &r)) fail("تجاوز نطاق المبلغ"); break;
        case Op::MUL: if (__builtin_mul_overflow(m, n, &r)) fail("تجاوز نطاق المبلغ"); r = roundDiv(r, MONEY_SCALE); break;
        case Op::DIV: if (!n) fail("قسمة على صفر"); if (__builtin_mul_overflow(m, MONEY_SCALE, &r)) fail("تجاوز نطاق المبلغ"); r = roundDiv(r, n); break;
        default: bad();
        }
        return money(r);
    }
    if (op == Op::ADD && x.is(K::Str) && y.is(K::Str)) {
        auto &s = static_cast<Str*>(x.o)->s, &t = static_cast<Str*>(y.o)->s;
        if (s.size() + t.size() > (256u << 20)) fail("النص أكبر من الحد");
        return S(s + t);
    }
    if (op == Op::ADD && x.is(K::List) && y.is(K::List)) {
        auto l = make<List>(); l->v = static_cast<List*>(x.o)->v; auto& r = static_cast<List*>(y.o)->v; l->v.insert(l->v.end(), r.begin(), r.end()); gc.allocated += l->v.size() * sizeof(Value); return Value::O(l);
    }
    if (op == Op::MUL && (x.is(K::Str) || x.is(K::List)) && y.t == T::Int) {
        int64_t n = std::max<int64_t>(0, y.i);
        size_t len = x.is(K::Str) ? static_cast<Str*>(x.o)->s.size() : static_cast<List*>(x.o)->v.size();
        if (len && (uint64_t)n > (16u << 20) / len) fail("نتيجة التكرار أكبر من الحد");
        if (x.is(K::Str)) { string r; for (int64_t i = 0; i < n; ++i) r += static_cast<Str*>(x.o)->s; return S(r); }
        auto l = make<List>(); for (int64_t i = 0; i < n; ++i) { auto& s = static_cast<List*>(x.o)->v; l->v.insert(l->v.end(), s.begin(), s.end()); } gc.allocated += l->v.size() * sizeof(Value); return Value::O(l);
    }
    bad(); return Value();
}

inline void VM::step(Frame& f, const Ins& in) {
    Proto* p = f.fn->p;
    auto name = [&](int k) -> const string& { return static_cast<Str*>(p->consts[k].o)->s; };
    auto unbound = [&](const string& n) { fail("الاسم \"" + n + "\" غير معرّف"); };
    switch (in.op) {
    case Op::PUSHK: push(p->consts[in.a]); break;
    case Op::NIL: push(Value()); break;
    case Op::TRUE_: push(Value::B(true)); break;
    case Op::FALSE_: push(Value::B(false)); break;
    case Op::POP: pop(); break;
    case Op::DUP: push(Value(stack.back())); break;
    case Op::DUP2: { Value a = stack[stack.size() - 2], b = stack.back(); push(a); push(b); } break;
    case Op::LOAD_G: { Value v = p->mod->vals[in.a]; if (undefined(v)) unbound(p->mod->names[in.a]); push(v); } break;
    case Op::STORE_G: p->mod->vals[in.a] = pop(); break;
    case Op::LOAD_L: { Value v = stack[f.base + in.a]; if (undefined(v)) unbound(p->localNames[in.a]); push(v); } break;
    case Op::STORE_L: stack[f.base + in.a] = stack.back(); pop(); break;
    case Op::LOAD_E: case Op::STORE_E: {
        Env* e = f.env; for (int i = 0; i < in.b; ++i) e = e->parent;
        if (in.op == Op::STORE_E) e->slots[in.a] = pop();
        else { Value v = e->slots[in.a]; if (undefined(v)) fail("متغير استُعمل قبل إسناده"); push(v); }
    } break;
    case Op::LOAD_B: push(builtins.at(name(in.a))); break;
    case Op::NEG: {
        Value v = pop();
        if (v.t == T::Int) { if (v.i == INT64_MIN) fail("تجاوز نطاق العدد الصحيح"); push(Value::I(-v.i)); }
        else if (v.t == T::Float) push(Value::F(-v.f));
        else if (v.is(K::Money)) push(money(-toMoney(v)));
        else fail("لا يمكن عكس إشارة " + typeName(v));
    } break;
    case Op::NOT_: push(Value::B(!truth(pop()))); break;
    case Op::ADD: case Op::SUB: case Op::MUL: case Op::DIV: case Op::IDIV: case Op::MOD: case Op::POW:
    case Op::EQ: case Op::NE: case Op::LT: case Op::LE: case Op::GT: case Op::GE: case Op::IN_OP: {
        Value& a = stack[stack.size() - 2]; const Value& b = stack.back();
        if (a.t == T::Int && b.t == T::Int) {  // المسار السريع للأعداد الصحيحة
            int64_t r;
            switch (in.op) {
            case Op::ADD: if (!__builtin_add_overflow(a.i, b.i, &r)) { a.i = r; stack.pop_back(); return; } break;
            case Op::SUB: if (!__builtin_sub_overflow(a.i, b.i, &r)) { a.i = r; stack.pop_back(); return; } break;
            case Op::LT: a = Value::B(a.i < b.i); stack.pop_back(); return;
            case Op::LE: a = Value::B(a.i <= b.i); stack.pop_back(); return;
            case Op::GT: a = Value::B(a.i > b.i); stack.pop_back(); return;
            case Op::EQ: a = Value::B(a.i == b.i); stack.pop_back(); return;
            default: break;
            }
        }
        Value r = binaryOp(in.op, a, b);
        stack.pop_back(); stack.back() = r;
    } break;
    case Op::JMP: f.ip = in.a; break;
    case Op::JF: if (!truth(pop())) f.ip = in.a; break;
    case Op::JFK: if (!truth(stack.back())) f.ip = in.a; break;
    case Op::JTK: if (truth(stack.back())) f.ip = in.a; break;
    case Op::JARG: if (!undefined(p->captures ? f.env->slots[in.b] : stack[f.base + in.b])) f.ip = in.a; break;
    case Op::CALLKW: callNamed(in.a, static_cast<List*>(p->consts[in.b].o)); break;
    case Op::SUPERGET: {
        Class* owner = f.fn->owner; if (!owner || !owner->parent) fail("هذا الصنف لا يرث من صنف أب");
        Value* m = owner->parent->method(name(in.a)); if (!m) fail("الصنف الأب ليس فيه دالة \"" + name(in.a) + "\"");
        push(Value::O(make<Bound>(f.self, static_cast<Func*>(m->o))));
    } break;
    case Op::CONCAT: {
        string r; size_t at = stack.size() - in.a;
        for (size_t i = at; i < stack.size(); ++i) { r += show(stack[i]); if (r.size() > (256u << 20)) fail("النص أكبر من الحد"); }
        stack.resize(at); gc.allocated += r.size(); push(S(r));
    } break;
    case Op::MATCH: {
        std::vector<Value> classes(stack.end() - in.b, stack.end()), out; stack.resize(stack.size() - in.b); size_t next = 0;
        bool ok = match(*p->patterns[in.a], stack.back(), classes, next, out);
        if (ok) for (auto& v : out) push(v);
        push(Value::B(ok));
    } break;
    case Op::INTERFACE: { auto c = make<Class>(name(in.a), nullptr); c->isInterface = true; push(Value::O(c)); } break;
    case Op::IMETHOD: static_cast<Class*>(stack.back().o)->required.push_back({name(in.a), in.b}); break;
    case Op::IMPLEMENTS: {
        Value i = pop(); auto c = static_cast<Class*>(stack.back().o);
        if (!i.is(K::Class) || !static_cast<Class*>(i.o)->isInterface) fail("\"ينفذ\" تتطلب واجهة");
        auto face = static_cast<Class*>(i.o);
        for (auto& r : face->required) {
            Value* m = c->method(r.first);
            if (!m) fail("الصنف " + c->name + " لا ينفذ \"" + r.first + "\" المطلوبة في الواجهة " + face->name);
            Proto* mp = static_cast<Func*>(m->o)->p;
            if (r.second < mp->nreq || r.second > mp->nparams) fail("توقيع \"" + r.first + "\" في " + c->name + " لا يطابق الواجهة " + face->name);
        }
        c->interfaces.push_back(face);
    } break;
    case Op::CALL: callValue(in.a); break;  // قد يُبطل f
    case Op::RET: {
        Value r = pop(); if (f.ctor) r = f.self;
        size_t base = f.base; frames.pop_back();
        stack.resize(base - 1); push(r);
    } break;
    case Op::CLOSURE: {
        auto fn = make<Func>(p->protos[in.a], f.env); fn->owner = f.fn->owner; push(Value::O(fn));
    } break;
    case Op::LIST: {
        auto l = make<List>(); l->v.assign(stack.end() - in.a, stack.end()); stack.resize(stack.size() - in.a); gc.allocated += in.a * sizeof(Value); push(Value::O(l));
    } break;
    case Op::DICT: {
        auto d = make<Dict>(); size_t at = stack.size() - 2 * in.a;
        for (int i = 0; i < in.a; ++i) d->set(stack[at + 2 * i], stack[at + 2 * i + 1]);
        stack.resize(at); gc.allocated += in.a * 96; push(Value::O(d));
    } break;
    case Op::INDEX: {
        Value k = pop(), o = pop();
        if (o.is(K::Dict)) { Value* v = static_cast<Dict*>(o.o)->find(k); if (!v) fail("فهرس غير صالح"); push(*v); break; }
        if (k.t != T::Int) fail("فهرس غير صالح");
        int64_t i = k.i;
        if (o.is(K::List)) { auto& v = static_cast<List*>(o.o)->v; if (i < 0) i += v.size(); if (i < 0 || i >= (int64_t)v.size()) fail("فهرس غير صالح"); push(v[i]); }
        else if (o.is(K::Str)) { auto s = static_cast<Str*>(o.o); if (i < 0) i += s->length(); if (i < 0 || i >= s->length()) fail("فهرس غير صالح"); push(S(s->at(i))); }
        else fail("فهرس غير صالح");
    } break;
    case Op::SETINDEX: {
        Value v = pop(), k = pop(), o = pop();
        if (o.is(K::Dict)) { guardDict(static_cast<Dict*>(o.o), k, v); static_cast<Dict*>(o.o)->set(k, v); gc.allocated += 96; }
        else if (o.is(K::List)) {
            auto& l = static_cast<List*>(o.o)->v; int64_t i = k.t == T::Int ? k.i : INT64_MIN; if (i < 0 && i != INT64_MIN) i += l.size();
            if (i < 0 || i >= (int64_t)l.size()) fail("فهرس غير صالح");
            guardList(static_cast<List*>(o.o), v); l[i] = v;
        } else fail("الإسناد بالفهرس يتطلب قائمة أو قاموساً");
    } break;
    case Op::GETATTR: {
        Value o = pop(); const string& n = name(in.a);
        if (o.is(K::Instance)) {
            auto i = static_cast<Instance*>(o.o); Value key = p->consts[in.a];
            if (Value* v = i->fields->find(key)) push(*v);
            else if (Value* m = i->cls->method(n)) push(Value::O(make<Bound>(o, static_cast<Func*>(m->o))));
            else fail("الكائن ليس فيه سمة \"" + n + "\"");
        } else if (o.is(K::Module)) {
            Value* v = static_cast<Module*>(o.o)->find(n); if (!v) fail("\"" + n + "\" غير موجود في مكتبة " + static_cast<Module*>(o.o)->name); push(*v);
        } else if (o.is(K::Dict) && static_cast<Dict*>(o.o)->find(p->consts[in.a])) push(*static_cast<Dict*>(o.o)->find(p->consts[in.a]));
        else push(method(o, n));
    } break;
    case Op::SETATTR: {
        Value v = pop(), o = pop();
        if (o.is(K::Instance)) static_cast<Instance*>(o.o)->fields->set(p->consts[in.a], v);
        else if (o.is(K::Dict)) { guardDict(static_cast<Dict*>(o.o), p->consts[in.a], v); static_cast<Dict*>(o.o)->set(p->consts[in.a], v); }
        else fail("لا يمكن الإسناد إلى سمة لـ " + typeName(o));
    } break;
    case Op::INVOKE: {
        const string& n = name(in.a); int argc = in.b; size_t at = stack.size() - argc - 1; Value o = stack[at];
        if (o.is(K::List) && argc == 1 && n == "أضف") {
            auto l = static_cast<List*>(o.o); if (l->v.size() >= 50000000) fail("القائمة أكبر من الحد");
            guardList(l, stack.back()); l->v.push_back(stack.back()); gc.allocated += sizeof(Value); stack.pop_back(); stack.back() = Value(); break;
        }
        if (o.is(K::Instance)) {
            auto i = static_cast<Instance*>(o.o);
            if (Value* v = i->fields->find(p->consts[in.a])) stack[at] = *v;
            else if (Value* m = i->cls->method(n)) { Value fn = *m; stack.insert(stack.begin() + at, fn); ++argc; }
            else fail("الصنف \"" + i->cls->name + "\" ليس فيه دالة \"" + n + "\"");
        } else if (o.is(K::Module)) {
            Value* v = static_cast<Module*>(o.o)->find(n); if (!v) fail("\"" + n + "\" غير موجود في مكتبة " + static_cast<Module*>(o.o)->name); stack[at] = *v;
        } else if (o.is(K::Dict) && static_cast<Dict*>(o.o)->find(p->consts[in.a])) stack[at] = *static_cast<Dict*>(o.o)->find(p->consts[in.a]);
        else stack[at] = method(o, n);
        callValue(argc);
    } break;
    case Op::SUPER: {
        Class* owner = f.fn->owner;
        if (!owner || !owner->parent) fail("هذا الصنف لا يرث من صنف أب");
        Value* m = owner->parent->method(name(in.a)); if (!m) fail("الصنف الأب ليس فيه دالة \"" + name(in.a) + "\"");
        Value fn = *m, self = f.self; size_t at = stack.size() - in.b;
        stack.insert(stack.begin() + at, fn);
        // يقبل الأسلوبين: الأصل.م(أ) و الأصل.م(ذات، أ)
        bool passed = in.b > 0 && stack[at + 1].t == T::Obj && self.t == T::Obj && stack[at + 1].o == self.o;
        if (!passed) stack.insert(stack.begin() + at + 1, self);
        callValue(in.b + (passed ? 0 : 1));
    } break;
    case Op::ITER: {
        Value v = pop(); Value src = v;
        if (v.is(K::Dict)) { auto l = make<List>(); for (auto& e : static_cast<Dict*>(v.o)->items) if (e.live) l->v.push_back(e.k); src = Value::O(l); }
        else if (!v.is(K::List) && !v.is(K::Str) && !v.is(K::Gen)) fail("لا يمكن التكرار على " + typeName(v));
        push(Value::O(make<Iter>(src)));
    } break;
    case Op::RANGE: {
        int64_t x[3] = {0, 0, 1}; size_t at = stack.size() - in.a;
        for (int i = 0; i < in.a; ++i) { if (stack[at + i].t != T::Int) fail("مدى يأخذ أعداداً صحيحة"); x[in.a == 1 ? 1 : i] = stack[at + i].i; }
        stack.resize(at); if (!x[2]) fail("خطوة المدى لا تكون صفراً");
        __int128 n = x[2] > 0 ? ((__int128)x[1] - x[0] + x[2] - 1) / x[2] : ((__int128)x[0] - x[1] - x[2] - 1) / -(__int128)x[2];
        auto it = make<Iter>(Value()); it->at = x[0]; it->step = x[2]; it->count = n < 0 ? 0 : n > INT64_MAX ? INT64_MAX : (int64_t)n; push(Value::O(it));
    } break;
    case Op::REPEAT: {
        Value v = pop(); if (v.t != T::Int || v.i < 0) fail("عدد مرات الكرر يجب أن يكون عددًا صحيحًا موجبًا");
        auto it = make<Iter>(v); push(Value::O(it));
    } break;
    case Op::NEXT: {
        auto it = static_cast<Iter*>(stack.back().o); Value s = it->src;
        if (it->count >= 0) { if ((int64_t)it->i >= it->count) f.ip = in.a; else push(Value::I((int64_t)((uint64_t)it->at + (uint64_t)it->step * it->i++))); }
        else if (s.t == T::Int) { if ((int64_t)it->i >= s.i) f.ip = in.a; else { ++it->i; push(Value()); } }
        else if (s.is(K::List)) { auto& v = static_cast<List*>(s.o)->v; if (it->i >= v.size()) f.ip = in.a; else push(v[it->i++]); }
        else if (s.is(K::Str)) { auto str = static_cast<Str*>(s.o); if ((int64_t)it->i >= str->length()) f.ip = in.a; else push(S(str->at(it->i++))); }
        else {
            size_t fi = frames.size() - 1; int target = in.a; Value out;
            bool more = resume(static_cast<Gen*>(s.o), out);  // قد يعيد تخصيص frames
            if (more) push(out); else frames[fi].ip = target;
        }
    } break;
    case Op::CLASS: {
        Value parent = pop(); if (parent.t != T::Nil && !parent.is(K::Class)) fail("لا يمكن الوراثة من " + typeName(parent));
        push(Value::O(make<Class>(name(in.a), parent.t == T::Nil ? nullptr : static_cast<Class*>(parent.o))));
    } break;
    case Op::METHOD: {
        Value m = pop(); auto c = static_cast<Class*>(stack.back().o);
        static_cast<Func*>(m.o)->owner = c; c->methods[name(in.a)] = m;
    } break;
    case Op::TRY: f.handlers.push_back({(size_t)in.a, stack.size() - f.base}); break;
    case Op::ENDTRY: f.handlers.pop_back(); break;
    case Op::THROW: {
        ArabError e; e.value = pop(); e.hasValue = true;
        e.msg = e.value.is(K::Instance) && static_cast<Instance*>(e.value.o)->fields->find(S("رسالة")) ? show(*static_cast<Instance*>(e.value.o)->fields->find(S("رسالة"))) : show(e.value);
        throw e;
    }
    case Op::YIELD: {
        Gen* g = f.gen; Value v = pop();
        g->ip = f.ip; g->handlers = f.handlers; g->stack.assign(stack.begin() + f.base, stack.end());
        size_t base = f.base; frames.pop_back(); stack.resize(base - 1); push(v); didYield = true;
    } break;
    case Op::IMPORT: {
        string dir = p->file; auto s = dir.find_last_of("/\\"); dir = s == string::npos ? "." : dir.substr(0, s);
        string lib = name(in.a); string item = in.b < 0 ? "" : name(in.b);
        Module* m = load(lib, dir);
        if (item.empty()) push(Value::O(m));
        else { Value* v = m->find(item); if (!v) fail("\"" + item + "\" غير موجود في مكتبة " + lib); push(*v); }
    } break;
    case Op::AWAIT: {
        if (!stack.back().is(K::Future)) fail("انتظر تتطلب وعداً وليس " + typeName(stack.back()));
        if (f.gen) {  // داخل مهمة: تعليق حتى يكتمل الوعد
            Gen* g = f.gen; Value v = pop();
            g->ip = f.ip; g->handlers = f.handlers; g->stack.assign(stack.begin() + f.base, stack.end());
            size_t base = f.base; frames.pop_back(); stack.resize(base - 1); push(v); didYield = true;
        } else {
            auto w = static_cast<Future*>(stack.back().o);
            if (!w->done) drive(w);
            w->observed = true; if (w->error) throw *w->error;
            stack.back() = w->result;
        }
    } break;
    case Op::CHECK: checkType(stack.back(), name(in.a), name(in.b)); break;
    }
}

inline void VM::run(size_t stopDepth) {
    const size_t rootMark = temps.size();
    GC& heap = gc;  // عنوان الكومة الخاصة بالخيط يُحسب مرة واحدة
    while (frames.size() > stopDepth) {
        Frame& f = frames.back();
        const Ins& in = f.fn->p->code[f.ip++];
        try {
            try {
                if (__builtin_expect(heap.allocated > heap.threshold, 0)) collect();
                if (__builtin_expect(!!pending, 0)) { ArabError e = *pending; pending.reset(); e.trace.clear(); throw e; }
                if (__builtin_expect(!!debug, 0)) debug(*this, in);
                // المسار السريع للتعليمات الأكثر تكراراً دون كلفة دخول step
                const size_t top = stack.size();
                switch (in.op) {
                case Op::LOAD_L: { const Value v = stack[f.base + in.a]; if (__builtin_expect(!undefined(v) && top < 1000000, 1)) { stack.push_back(v); continue; } } break;
                case Op::PUSHK: if (__builtin_expect(top < 1000000, 1)) { stack.push_back(f.fn->p->consts[in.a]); continue; } break;
                case Op::LOAD_G: { const Value v = f.fn->p->mod->vals[in.a]; if (__builtin_expect(!undefined(v) && top < 1000000, 1)) { stack.push_back(v); continue; } } break;
                case Op::JF: { const Value& v = stack.back(); if (v.t == T::Bool) { const bool go = v.b; stack.pop_back(); if (!go) f.ip = in.a; continue; } } break;
                case Op::ADD: case Op::SUB: case Op::LT: {
                    Value& a = stack[top - 2]; const Value& b = stack[top - 1];
                    if (a.t == T::Int && b.t == T::Int) {
                        int64_t r;
                        if (in.op == Op::LT) a = Value::B(a.i < b.i);
                        else if (in.op == Op::ADD ? __builtin_add_overflow(a.i, b.i, &r) : __builtin_sub_overflow(a.i, b.i, &r)) break;
                        else a.i = r;
                        stack.pop_back(); continue;
                    }
                } break;
                default: break;
                }
                step(f, in);
            }
            catch (const std::runtime_error& x) { fail(x.what()); }  // أخطاء المضيف قابلة للالتقاط
            if (didYield) return;
        } catch (ArabError& e) {
            temps.resize(rootMark);
            if (!e.line) { e.line = in.line; e.file = frames.empty() ? "" : frames.back().fn->p->file; }
            // فك الأطر حتى أقرب معالج ضمن هذا المستوى
            while (frames.size() > stopDepth && frames.back().handlers.empty()) {
                Frame& top = frames.back();
                if (e.trace.size() < 1500) e.trace += "\n  في " + top.fn->p->name + " (" + top.fn->p->file + ":" + std::to_string(top.fn->p->code[top.ip ? top.ip - 1 : 0].line) + ")";
                size_t base = top.base; frames.pop_back(); stack.resize(base - 1);
            }
            if (frames.size() <= stopDepth) throw;
            Frame& h = frames.back(); Handler hd = h.handlers.back(); h.handlers.pop_back();
            stack.resize(h.base + hd.depth); h.ip = hd.ip;
            push(e.hasValue ? e.value : S("خطأ في السطر " + std::to_string(e.line) + ": " + e.msg));
        }
    }
}
}
