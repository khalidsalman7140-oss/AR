// ARAB 2 — التوازي: خيوط حقيقية بذاكرة معزولة تتبادل نسخ الرسائل (لا ذاكرة مشتركة = لا سباقات بيانات)
#pragma once
#include <atomic>
#include <condition_variable>
#include <deque>
#include <list>
#include "async.hpp"

namespace arab {
struct Channel;
struct Msg {  // نسخة مستقلة عن أي كومة
    enum Kind { Nil, Bool, Int, Float, Str, Money, List, Dict, Chan } kind = Nil;
    bool b = false; int64_t i = 0; double f = 0; __int128 m = 0; string s; std::vector<Msg> items; std::shared_ptr<Channel> chan;
};
struct Channel { std::deque<Msg> q; size_t cap; bool closed = false; explicit Channel(size_t c) : cap(c) {} };

// منسق واحد: يكشف الجمود عندما تنتظر كل الخيوط شرطاً لن يتحقق
struct Hub {
    std::mutex m; std::condition_variable cv; std::list<std::function<bool()>> waiting; int live = 1; bool dead = false;
    void checkDead() {
        if ((int)waiting.size() < live) return;
        for (auto& ready : waiting) if (ready()) return;
        dead = true; cv.notify_all();
    }
    void wait(std::unique_lock<std::mutex>& l, std::function<bool()> ready) {
        if (ready()) return;
        auto it = waiting.insert(waiting.end(), ready); checkDead();
        cv.wait(l, [&] { return ready() || dead; });
        waiting.erase(it);
        if (!ready()) fail("جمود: كل المهام تنتظر بعضها");
    }
};
inline Hub& hub() { static Hub h; return h; }

struct Task { std::thread thread; bool done = false, failed = false; Msg result; string error; std::vector<std::shared_ptr<Channel>> channels; };
struct ChanHandle : Module { std::shared_ptr<Channel> c; explicit ChanHandle(std::shared_ptr<Channel> c) : Module("قناة"), c(std::move(c)) {} };

inline Value wrapChannel(std::shared_ptr<Channel> c);
inline Msg encode(const Value& v, int depth = 0) {
    if (depth > 100) fail("لا يمكن إرسال بنية دائرية أو عميقة جداً");
    Msg r;
    if (v.t == T::Nil) return r;
    if (v.t == T::Bool) { r.kind = Msg::Bool; r.b = v.b; return r; }
    if (v.t == T::Int) { r.kind = Msg::Int; r.i = v.i; return r; }
    if (v.t == T::Float) { r.kind = Msg::Float; r.f = v.f; return r; }
    if (v.is(K::Str)) { r.kind = Msg::Str; r.s = static_cast<Str*>(v.o)->s; return r; }
    if (v.is(K::Money)) { r.kind = Msg::Money; r.m = toMoney(v); return r; }
    if (v.is(K::List)) { r.kind = Msg::List; for (auto& x : list(v)->v) r.items.push_back(encode(x, depth + 1)); return r; }
    if (v.is(K::Dict)) { r.kind = Msg::Dict; for (auto& e : static_cast<Dict*>(v.o)->items) if (e.live) { r.items.push_back(encode(e.k, depth + 1)); r.items.push_back(encode(e.v, depth + 1)); } return r; }
    if (v.is(K::Module)) if (auto h = dynamic_cast<ChanHandle*>(v.o)) { r.kind = Msg::Chan; r.chan = h->c; return r; }
    fail("لا يمكن نقل " + typeName(v) + " بين المهام (البيانات والقنوات فقط)");
}
inline Value decodeMsg(const Msg& m) {
    switch (m.kind) {
    case Msg::Nil: return Value(); case Msg::Bool: return Value::B(m.b); case Msg::Int: return Value::I(m.i); case Msg::Float: return Value::F(m.f);
    case Msg::Str: return S(m.s); case Msg::Money: return money(m.m); case Msg::Chan: return wrapChannel(m.chan);
    case Msg::List: { auto l = make<List>(); for (auto& x : m.items) l->v.push_back(decodeMsg(x)); return Value::O(l); }
    case Msg::Dict: { auto d = make<Dict>(); for (size_t i = 0; i < m.items.size(); i += 2) d->set(decodeMsg(m.items[i]), decodeMsg(m.items[i + 1])); return Value::O(d); }
    }
    return Value();
}
inline Value wrapChannel(std::shared_ptr<Channel> c) {
    auto h = make<ChanHandle>(c);
    def(h, "أرسل", [c](VM&, Args& a) { arity(a, 1, 1, "أرسل"); Msg m = encode(a[0]); auto& H = hub(); std::unique_lock<std::mutex> l(H.m);
        H.wait(l, [c] { return c->closed || c->q.size() < c->cap; }); if (c->closed) fail("الإرسال إلى قناة مغلقة"); c->q.push_back(std::move(m)); H.cv.notify_all(); return Value(); });
    def(h, "استقبل", [c](VM&, Args&) { Msg m; { auto& H = hub(); std::unique_lock<std::mutex> l(H.m);
        H.wait(l, [c] { return c->closed || !c->q.empty(); }); if (!c->q.empty()) { m = std::move(c->q.front()); c->q.pop_front(); H.cv.notify_all(); } } return decodeMsg(m); });
    def(h, "أغلق", [c](VM&, Args&) { auto& H = hub(); std::lock_guard<std::mutex> l(H.m); c->closed = true; H.cv.notify_all(); return Value(); });
    return Value::O(h);
}
inline std::vector<std::shared_ptr<Task>>& tasks() { static std::vector<std::shared_ptr<Task>> t; return t; }  // محمي بـ hub().m
inline std::atomic<int> running{0};

inline void worker(std::shared_ptr<Task> t, string path, string fn, std::vector<Msg> args, std::vector<string> search, string root) {
    Msg result; string error; bool failed = false;
    struct Release { ~Release() { releaseGc(); } } release;  // بعد هدم الآلة
    try {
        VM vm; installBuiltins(vm); vm.searchPath = search; vm.projectRoot = root;
        string lib = U8(U(path).stem()), dir = U8(U(path).parent_path());
        Module* m = vm.load(lib, dir.empty() ? "." : dir);
        Value* f = m->find(fn); if (!f) fail("الدالة \"" + fn + "\" غير موجودة في " + lib);
        Args a; for (auto& x : args) { a.push_back(decodeMsg(x)); vm.temps.push_back(a.back()); }
        Value r = vm.call(*f, a); vm.temps.push_back(r);
        if (r.is(K::Future)) { auto w = static_cast<Future*>(r.o); vm.drive(w); r = take(w); vm.temps.push_back(r); }
        vm.settleAll(); result = encode(r);
    } catch (ArabError& e) { failed = true; error = e.msg + " (سطر " + std::to_string(e.line) + ")"; }
    catch (std::exception& e) { failed = true; error = e.what(); }
    auto& H = hub(); std::lock_guard<std::mutex> l(H.m);
    t->result = std::move(result); t->error = error; t->failed = failed; t->done = true;
    --H.live; --running; H.cv.notify_all(); H.checkDead();
}
inline void parallelModule(VM& vm, Module* m) {
    (void)vm;
    def(m, "قناة", [](VM&, Args& a) { arity(a, 0, 1, "قناة"); int64_t c = a.size() ? integer(a[0]) : 1000; if (c < 1) fail("سعة القناة موجبة"); return wrapChannel(std::make_shared<Channel>(c)); });
    def(m, "الأنوية", [](VM&, Args&) { return Value::I(std::max(1u, std::thread::hardware_concurrency())); });
    def(m, "شغل", [](VM& vm, Args& a) {
        if (a.empty() || !a[0].is(K::Func)) fail("توازي.شغل(دالة_من_وحدة، وسائط...)");
        auto f = static_cast<Func*>(a[0].o);
        if (f->p->mod->path.empty() || f->env || f->owner) fail("دالة المهمة يجب أن تكون دالة عليا في وحدة مستوردة (ملف مستقل)");
        auto t = std::make_shared<Task>(); std::vector<Msg> args; for (size_t i = 1; i < a.size(); ++i) args.push_back(encode(a[i]));
        { auto& H = hub(); std::lock_guard<std::mutex> l(H.m); if (running >= 256) fail("الحد الأقصى 256 مهمة متزامنة"); ++H.live; ++running; tasks().push_back(t); }
        t->thread = std::thread(worker, t, f->p->mod->path, f->p->name, std::move(args), vm.searchPath, vm.projectRoot);
        auto h = make<Module>("مهمة");
        def(h, "انتظر", [t](VM&, Args&) { { auto& H = hub(); std::unique_lock<std::mutex> l(H.m); H.wait(l, [t] { return t->done; }); }
            if (t->failed) fail("فشلت المهمة: " + t->error); return decodeMsg(t->result); });
        def(h, "انتهت", [t](VM&, Args&) { std::lock_guard<std::mutex> l(hub().m); return Value::B(t->done); });
        return Value::O(h);
    });
}
// عند انتهاء البرنامج: تُنتظر المهام، ويُبلّغ عن فشل ما لم ينتظره أحد
inline void joinTasks() {
    auto& H = hub();
    for (size_t i = 0;; ++i) {
        std::shared_ptr<Task> t;
        { std::lock_guard<std::mutex> l(H.m); if (i >= tasks().size()) break; t = tasks()[i]; }
        { std::unique_lock<std::mutex> l(H.m); try { H.wait(l, [t] { return t->done; }); } catch (ArabError& e) { std::cerr << e.msg << std::endl; std::cerr.flush(); std::_Exit(1); } }
        if (t->thread.joinable()) t->thread.join();
    }
}
}
