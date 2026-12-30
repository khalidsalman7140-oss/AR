// ARAB 2 — حلقة الأحداث: مهام غير متزامنة تعاونية ومقابس غير حاجبة وخادم متزامن
#pragma once
#include "stdlib.hpp"

namespace arab {
using Clock = std::chrono::steady_clock;
inline Future* newFuture(VM& vm) { auto f = make<Future>(); vm.live.insert(f); return f; }
inline void settle(VM& vm, Future* f) {
    f->done = true; auto then = std::move(f->then); f->then.clear(); vm.live.erase(f);
    for (auto& cb : then) cb();
}
inline void resolve(VM& vm, Future* f, const Value& v) { if (!f->done) { f->result = v; settle(vm, f); } }
inline void reject(VM& vm, Future* f, const ArabError& e) {
    if (f->done) return;
    f->error = std::make_shared<ArabError>(e); if (f->then.empty()) vm.failed.push_back(f); settle(vm, f);
}
inline Value take(Future* f) { f->observed = true; if (f->error) throw *f->error; return f->result; }
inline void timer(VM& vm, double seconds, std::shared_ptr<bool> cancelled, std::function<void()> fire) {
    vm.timers.emplace(Clock::now() + std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(seconds)), Timer{std::move(cancelled), std::move(fire)});
}
inline void onIo(VM& vm, int fd, short events, std::function<void()> fire) { vm.io.push_back({fd, events, std::move(fire)}); }

inline void VM::spawn(Gen* g) {
    Future* f = newFuture(*this); f->coro = g; push(Value::O(f));
    ready.push_back({f, Value(), nullptr});
}
inline void VM::stepTask() {
    Ready r = ready.front(); ready.pop_front();
    if (r.task->done) return;
    size_t mark = temps.size(); temps.push_back(Value::O(r.task)); temps.push_back(r.send);
    try {
        Value out; bool waiting = resume(r.task->coro, out, &r.send, r.error.get());
        if (!waiting) resolve(*this, r.task, out);
        else {  // out هو الوعد المنتظَر
            if (!out.is(K::Future)) fail("انتظر تتطلب وعداً (ناتج دالة غير_متزامن) وليس " + typeName(out));
            auto w = static_cast<Future*>(out.o); Future* task = r.task;
            if (w == task) fail("مهمة تنتظر نفسها");
            auto wake = [this, task, w] { w->observed = true; ready.push_back({task, w->result, w->error}); };
            if (w->done) wake(); else w->then.push_back(wake);
        }
    } catch (ArabError& e) { temps.resize(mark); reject(*this, r.task, e); }
    temps.resize(mark);
}
inline void VM::drive(Future* until) {
    if (driving) fail("انتظر متداخلة داخل استدعاء متزامن؛ اجعل الدالة غير_متزامن");
    driving = true; struct Reset { bool& b; ~Reset() { b = false; } } reset{driving};
    while (!until || !until->done) {
        if (gc.allocated > gc.threshold) collect();
        for (size_t n = ready.size(); n; --n) stepTask();
        if (until && until->done) break;
        while (!timers.empty() && *timers.begin()->second.cancelled) timers.erase(timers.begin());
        if (ready.empty() && timers.empty() && io.empty()) { if (until) fail("جمود: لا شيء سيكمل الوعد المنتظَر"); break; }
        int timeout = -1;
        if (!ready.empty()) timeout = 0;
        else if (!timers.empty()) timeout = (int)std::max<long long>(0, std::chrono::duration_cast<std::chrono::milliseconds>(timers.begin()->first - Clock::now()).count() + 1);
        std::vector<os::PollFd> fds; for (auto& w : io) { os::PollFd f{}; f.fd = w.fd; f.events = w.events; fds.push_back(f); }
        if (os::pollFds(fds.data(), fds.size(), timeout) > 0) {
            std::vector<std::function<void()>> fire; std::vector<IoWait> keep;
            for (size_t i = 0; i < fds.size(); ++i) if (fds[i].revents) fire.push_back(std::move(io[i].fire)); else keep.push_back(std::move(io[i]));
            io.swap(keep);
            for (auto& f : fire) f();
        }
        while (!timers.empty() && timers.begin()->first <= Clock::now()) { auto t = std::move(timers.begin()->second); timers.erase(timers.begin()); if (!*t.cancelled) t.fire(); }
    }
}
using os::nonblocking;
// يكتب كل البيانات دون حجب الحلقة
inline void writeAll(VM& vm, std::shared_ptr<Stream> s, std::shared_ptr<string> data, size_t at, std::function<void(bool)> done) {
    while (at < data->size()) {
        auto n = ::send(s->fd, data->data() + at, (int)std::min<size_t>(data->size() - at, 1 << 20), MSG_NOSIGNAL);
        if (n < 0 && os::wouldBlock()) { onIo(vm, s->fd, POLLOUT, [&vm, s, data, at, done] { writeAll(vm, s, data, at, done); }); return; }
        if (n <= 0) { done(false); return; }
        at += n;
    }
    done(true);
}
inline ArabError netError(const string& m) { ArabError e; e.msg = m; return e; }
inline Value connection(std::shared_ptr<Stream> s) {
    auto o = make<Module>("اتصال");
    def(o, "استقبل", [s](VM& vm, Args&) {
        Future* f = newFuture(vm); if (s->fd < 0) { reject(vm, f, netError("الاتصال مغلق")); return Value::O(f); }
        onIo(vm, s->fd, POLLIN, [&vm, s, f] { char b[16384]; auto n = ::recv(s->fd, b, sizeof b, 0); if (n < 0) reject(vm, f, netError("فشل الاستقبال")); else resolve(vm, f, S(string(b, n))); });
        return Value::O(f); });
    def(o, "أرسل", [s](VM& vm, Args& a) { arity(a, 1, 1, "أرسل"); Future* f = newFuture(vm);
        writeAll(vm, s, std::make_shared<string>(str(a[0])), 0, [&vm, f](bool ok) { if (ok) resolve(vm, f, Value()); else reject(vm, f, netError("فشل الإرسال")); });
        return Value::O(f); });
    def(o, "أغلق", [s](VM& vm, Args&) { if (s->fd >= 0) { for (size_t i = vm.io.size(); i--;) if (vm.io[i].fd == s->fd) vm.io.erase(vm.io.begin() + i); os::closeSocket(s->fd); s->fd = -1; } return Value(); });
    return Value::O(o);
}
inline std::shared_ptr<Stream> listenOn(int port, bool publicAddress) {
    auto s = std::make_shared<Stream>(); s->fd = socket(AF_INET, SOCK_STREAM, 0); os::reuseAddress(s->fd);
    sockaddr_in ad{}; ad.sin_family = AF_INET; ad.sin_port = htons(port); ad.sin_addr.s_addr = htonl(publicAddress ? INADDR_ANY : INADDR_LOOPBACK);
    if (bind(s->fd, (sockaddr*)&ad, sizeof ad) || listen(s->fd, 512)) fail("تعذر فتح المنفذ " + std::to_string(port));
    nonblocking(s->fd); return s;
}
// ---- خادم HTTP متزامن ----
struct Server { std::shared_ptr<Stream> sock; Value handler; int64_t left; int64_t open = 0; Future* done; };
inline void finishRequest(VM& vm, std::shared_ptr<Server> sv) { --sv->open; if (!sv->left && !sv->open) resolve(vm, sv->done, Value()); }
inline void respond(VM& vm, std::shared_ptr<Server> sv, std::shared_ptr<Stream> c, int code, const string& type, const string& body) {
    writeAll(vm, c, std::make_shared<string>(httpResponse(code, type, body)), 0, [&vm, sv, c](bool) {
        if (c->fd >= 0) { os::closeSocket(c->fd); c->fd = -1; }  // الإغلاق فوري ولا ينتظر تنظيف المؤقتات
        finishRequest(vm, sv); });
}
inline void handle(VM& vm, std::shared_ptr<Server> sv, std::shared_ptr<Stream> c, const string& raw) {
    int code = 200; string body, type = "text/plain";
    Request q; if (!parseRequest(raw, q)) { respond(vm, sv, c, 400, type, "طلب غير صالح"); return; }
    size_t mark = vm.temps.size();
    auto failed = [&vm, sv, c](const ArabError& e) { std::cerr << "خطأ في معالجة الطلب (سطر " << e.line << "): " << e.msg << std::endl; respond(vm, sv, c, 500, "text/plain", "خطأ داخلي"); };
    try {
        Value req = requestValue(q); vm.temps.push_back(req);
        Value r = vm.call(sv->handler, {req}); vm.temps.push_back(r);
        if (r.is(K::Future)) {
            auto f = static_cast<Future*>(r.o);
            auto send = [&vm, sv, c, f, failed] { f->observed = true; if (f->error) { failed(*f->error); return; }
                try { int code = 200; string body, type = "text/plain"; responseParts(f->result, code, type, body); respond(vm, sv, c, code, type, body); } catch (ArabError& e) { failed(e); } };
            if (f->done) send(); else f->then.push_back(send);
        } else { responseParts(r, code, type, body); respond(vm, sv, c, code, type, body); }
    } catch (ArabError& e) { vm.temps.resize(mark); failed(e); return; }
    vm.temps.resize(mark);
}
inline void readRequest(VM& vm, std::shared_ptr<Server> sv, std::shared_ptr<Stream> c, std::shared_ptr<string> buf, std::shared_ptr<bool> over) {
    onIo(vm, c->fd, POLLIN, [&vm, sv, c, buf, over] {
        char b[16384]; auto n = ::recv(c->fd, b, sizeof b, 0);
        if (n <= 0) { if (!*over) { *over = true; finishRequest(vm, sv); } return; }
        buf->append(b, n);
        int state = requestState(*buf);
        if (state == 0) readRequest(vm, sv, c, buf, over);
        else { *over = true; handle(vm, sv, c, state < 0 ? string() : *buf); }
    });
}
inline void acceptLoop(VM& vm, std::shared_ptr<Server> sv) {
    onIo(vm, sv->sock->fd, POLLIN, [&vm, sv] {
        for (int fd; sv->left && (fd = ::accept(sv->sock->fd, nullptr, nullptr)) >= 0;) {
            nonblocking(fd); auto c = std::make_shared<Stream>(); c->fd = fd; if (sv->left > 0) --sv->left; ++sv->open;
            auto over = std::make_shared<bool>(false);
            readRequest(vm, sv, c, std::make_shared<string>(), over);
            std::weak_ptr<Stream> weak = c;
            timer(vm, 10, over, [&vm, sv, weak, over] {  // اتصال خامل
                *over = true; auto c = weak.lock(); if (c) for (size_t i = vm.io.size(); i--;) if (vm.io[i].fd == c->fd) vm.io.erase(vm.io.begin() + i);
                finishRequest(vm, sv); });
        }
        if (sv->left) acceptLoop(vm, sv);
    });
}
inline void eventsModule(VM&, Module* m) {
    def(m, "نم", [](VM& vm, Args& a) { arity(a, 1, 1, "نم"); double s = number(a[0]); if (s < 0 || s > 86400) fail("مدة غير صالحة"); Future* f = newFuture(vm);
        timer(vm, s, std::make_shared<bool>(false), [&vm, f] { resolve(vm, f, Value()); }); return Value::O(f); });
    def(m, "اجمع", [](VM& vm, Args& a) { arity(a, 1, 1, "اجمع"); auto items = list(a[0])->v; Future* all = newFuture(vm);
        auto out = make<List>(); out->v.resize(items.size()); all->keep.push_back(Value::O(out)); for (auto& x : items) { if (!x.is(K::Future)) fail("اجمع تأخذ قائمة وعود"); all->keep.push_back(x); }
        auto left = std::make_shared<size_t>(items.size()); if (items.empty()) resolve(vm, all, Value::O(out));
        for (size_t i = 0; i < items.size(); ++i) { auto f = static_cast<Future*>(items[i].o);
            auto cb = [&vm, all, out, f, i, left] { f->observed = true; if (all->done) return; if (f->error) { reject(vm, all, *f->error); return; } out->v[i] = f->result; if (!--*left) resolve(vm, all, Value::O(out)); };
            if (f->done) cb(); else f->then.push_back(cb); }
        return Value::O(all); });
    def(m, "استمع", [](VM&, Args& a) { require(perms.net, "شبكة"); arity(a, 1, 1, "استمع"); auto s = listenOn((int)integer(a[0]), false);
        auto o = make<Module>("مستمع");
        def(o, "اقبل", [s](VM& vm, Args&) { Future* f = newFuture(vm);
            onIo(vm, s->fd, POLLIN, [&vm, s, f] { int fd = ::accept(s->fd, nullptr, nullptr); if (fd < 0) { reject(vm, f, netError("فشل قبول الاتصال")); return; } nonblocking(fd); auto c = std::make_shared<Stream>(); c->fd = fd; resolve(vm, f, connection(c)); });
            return Value::O(f); });
        def(o, "أغلق", [s](VM& vm, Args&) { if (s->fd >= 0) { for (size_t i = vm.io.size(); i--;) if (vm.io[i].fd == s->fd) vm.io.erase(vm.io.begin() + i); os::closeSocket(s->fd); s->fd = -1; } return Value(); });
        return Value::O(o); });
    def(m, "اتصل", [](VM& vm, Args& a) { require(perms.net, "شبكة"); arity(a, 2, 2, "اتصل");
        addrinfo hints{}, *res = nullptr; hints.ai_socktype = SOCK_STREAM;
        if (getaddrinfo(str(a[0]).c_str(), std::to_string(integer(a[1])).c_str(), &hints, &res)) fail("تعذر العثور على المضيف");
        auto c = std::make_shared<Stream>(); c->fd = socket(res->ai_family, res->ai_socktype, res->ai_protocol); nonblocking(c->fd);
        int rc = ::connect(c->fd, res->ai_addr, res->ai_addrlen); freeaddrinfo(res);
        Future* f = newFuture(vm);
        if (rc && !os::wouldBlock()) reject(vm, f, netError("تعذر الاتصال"));
        else onIo(vm, c->fd, POLLOUT, [&vm, c, f] { if (os::socketError(c->fd)) reject(vm, f, netError("تعذر الاتصال")); else resolve(vm, f, connection(c)); });
        return Value::O(f); });
    def(m, "اخدم", [](VM& vm, Args& a) { require(perms.net, "شبكة"); arity(a, 2, 3, "اخدم");
        auto sv = std::make_shared<Server>(); sv->sock = listenOn((int)integer(a[0]), false); sv->handler = a[1]; sv->left = a.size() > 2 ? integer(a[2]) : -1;
        sv->done = newFuture(vm); sv->done->keep.push_back(a[1]);
        std::cout << "الخادم المتزامن يعمل على المنفذ " << integer(a[0]) << std::endl;
        if (sv->left) acceptLoop(vm, sv); else resolve(vm, sv->done, Value());
        return Value::O(sv->done); });
}
}
