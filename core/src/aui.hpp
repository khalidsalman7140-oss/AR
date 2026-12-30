// ARAB 2 — AUI 1.0: البروتوكول الموحد، محولات اللغات (ملفات بيانات)، والبوابة الشبكية
#pragma once
#include <map>
#include "stdlib.hpp"
#include "process.hpp"

namespace arab {
inline Value field(const Value& v, const char* k) { if (!v.is(K::Dict)) return Value(); auto x = static_cast<Dict*>(v.o)->find(S(k)); return x ? *x : Value(); }
inline string text(const Value& v) { return v.is(K::Str) ? static_cast<Str*>(v.o)->s : ""; }

// قناة سطرية: عملية فرعية أو مقبس TCP
struct Link {
    std::unique_ptr<os::Process> p; std::unique_ptr<Stream> sock; string buffer; size_t limit = 16u << 20;
    bool write(const string& s) { return p ? p->write(s) : sock && sendAll(sock->fd, s); }
    int readLine(string& line, int ms) {
        if (p) return p->readLine(line, ms);
        auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds(ms);
        for (;;) {
            auto at = buffer.find('\n'); if (at != string::npos) { line = buffer.substr(0, at); buffer.erase(0, at + 1); return 1; }
            auto left = std::chrono::duration_cast<std::chrono::milliseconds>(end - std::chrono::steady_clock::now()).count(); if (left <= 0) return 0;
            os::PollFd f{}; f.fd = sock->fd; f.events = POLLIN; if (os::pollFds(&f, 1, (int)std::min<long long>(left, 200)) <= 0) continue;
            char b[8192]; auto n = ::recv(sock->fd, b, sizeof b, 0); if (n <= 0) return -1; buffer.append(b, n); if (buffer.size() > limit) return -1;
        }
    }
    void close() { if (p) p->stop(); sock.reset(); }
};
struct Peer { Link link; int64_t next = 0; int timeout = 60000; bool closed = false; string language; bool modern = false; string lastError = "null"; };
struct RefHandle : Module { std::shared_ptr<Peer> peer; int64_t id; RefHandle(std::shared_ptr<Peer> p, int64_t id) : Module("مرجع"), peer(std::move(p)), id(id) {} };

// ---- ترميز القيم ----
inline string auiEncode(const Value& v, const Peer* w, int depth = 0) {
    if (depth > 100) fail("بنية دائرية أو أعمق من الحد");
    const int64_t safe = 9007199254740992LL;  // 2^53: أقصى عدد دقيق في JavaScript
    if (v.t == T::Int && w && w->modern && (v.i > safe || v.i < -safe)) return "{\"$aui\": \"int\", \"v\": \"" + std::to_string(v.i) + "\"}";
    if (v.is(K::Money) && w && w->modern) return "{\"$aui\": \"decimal\", \"v\": \"" + show(v) + "\"}";
    if (v.is(K::Module)) if (auto h = dynamic_cast<RefHandle*>(v.o)) { if (h->peer.get() != w) fail("المرجع يخص جسراً آخر"); return "{\"$aui\": \"ref\", \"id\": " + std::to_string(h->id) + "}"; }
    if (v.is(K::List)) { string r; for (auto& x : list(v)->v) r += (r.empty() ? "" : ", ") + auiEncode(x, w, depth + 1); return "[" + r + "]"; }
    if (v.is(K::Dict) || v.is(K::Instance)) {
        Dict* d = v.is(K::Dict) ? static_cast<Dict*>(v.o) : static_cast<Instance*>(v.o)->fields; string r, pairs; bool reserved = d->find(S("$aui")) != nullptr;
        for (auto& e : d->items) if (e.live) { string k = toJson(S(show(e.k))), val = auiEncode(e.v, w, depth + 1); r += (r.empty() ? "" : ", ") + k + ": " + val; pairs += (pairs.empty() ? "" : ", ") + ("[" + k + ", " + val + "]"); }
        return reserved ? "{\"$aui\": \"map\", \"v\": [" + pairs + "]}" : "{" + r + "}";
    }
    return toJson(v);
}
inline Value refValue(std::shared_ptr<Peer> w, int64_t id, const string& type);
inline Value auiDecode(const Value& v, const std::shared_ptr<Peer>& w) {
    if (v.is(K::List)) { for (auto& x : list(v)->v) x = auiDecode(x, w); return v; }
    if (!v.is(K::Dict)) return v;
    auto d = static_cast<Dict*>(v.o); Value tag = field(v, "$aui");
    if (tag.is(K::Str) && w->modern) {
        string t = text(tag);
        if (t == "int") { errno = 0; char* end; string s = text(field(v, "v")); long long x = std::strtoll(s.c_str(), &end, 10); if (s.empty() || *end || errno) return S(s); return Value::I(x); }
        if (t == "decimal") return parseMoney(S(text(field(v, "v"))));
        if (t == "ref") return refValue(w, integer(field(v, "id")), text(field(v, "type")));
        if (t == "map") { auto m = make<Dict>(); Value pairs = field(v, "v"); for (auto& p : list(pairs)->v) { auto& kv = list(p)->v; if (kv.size() == 2) m->set(kv[0], auiDecode(kv[1], w)); } return Value::O(m); }
    }
    for (auto& e : d->items) if (e.live) e.v = auiDecode(e.v, w);
    return v;
}
inline Value rpcRaw(Peer& w, const string& method, const string& params, bool* failed = nullptr) {
    if (w.closed) fail("الجسر مغلق");
    int64_t id = ++w.next;
    if (!w.link.write("{\"jsonrpc\": \"2.0\", \"id\": " + std::to_string(id) + ", \"method\": " + toJson(S(method)) + ", \"params\": " + params + "}\n")) { w.closed = true; fail("توقف العامل (تعذر الإرسال)"); }
    auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds(w.timeout);
    for (;;) {
        string line; auto left = std::chrono::duration_cast<std::chrono::milliseconds>(end - std::chrono::steady_clock::now()).count();
        int r = w.link.readLine(line, (int)std::max<long long>(0, left));
        if (r == 0) { w.closed = true; w.link.close(); fail("انتهت مهلة العامل في " + method); }
        if (r < 0) { w.closed = true; w.link.close(); fail("توقف العامل قبل الرد على " + method); }
        if (line.empty() || line[0] != '{') { std::cerr << line << std::endl; continue; }
        Value m; try { m = fromJson(line); } catch (ArabError&) { std::cerr << line << std::endl; continue; }
        Value got = field(m, "id"); if (got.t != T::Int || got.i != id) continue;
        Value err = field(m, "error");
        if (err.t != T::Nil) {
            w.lastError = toJson(err); if (failed) { *failed = true; return Value(); }
            string message = text(field(err, "message")); fail("خطأ من العامل: " + (message.empty() ? w.lastError : message));
        }
        return field(m, "result");
    }
}
inline Value rpc(const std::shared_ptr<Peer>& w, const string& method, const Args& args, size_t from = 0, const string& prefix = "") {
    string p = prefix; for (size_t i = from; i < args.size(); ++i) p += (p.empty() ? "" : ", ") + auiEncode(args[i], w.get());
    return auiDecode(rpcRaw(*w, method, "[" + p + "]"), w);
}
inline void handshake(Peer& w, const string& token) {
    bool failed = false; int timeout = w.timeout; w.timeout = 30000;
    Value r = rpcRaw(w, "aui.hello", "[{\"protocol\": \"1.0\", \"client\": \"arab\"" + (token.empty() ? "" : ", \"token\": " + toJson(S(token))) + "}]", &failed);
    w.timeout = timeout;
    if (!failed) { string v = text(field(r, "protocol")); if (v.rfind("1.", 0) != 0) fail("إصدار AUI غير مدعوم: " + v); w.modern = true; w.language = text(field(r, "language")); }
    else if (!token.empty()) fail("رفض العامل المصادقة");
}
inline Value refValue(std::shared_ptr<Peer> w, int64_t id, const string& type) {
    auto h = make<RefHandle>(w, id); val(h, "النوع", S(type));
    def(h, "استدع", [w, id](VM&, Args& a) { if (a.empty()) fail("استدع(اسم_الدالة، وسائط...)"); return rpc(w, "aui.call", a, 1, std::to_string(id) + ", " + toJson(S(str(a[0])))); });
    def(h, "اقرأ", [w, id](VM&, Args& a) { arity(a, 1, 1, "اقرأ"); return rpc(w, "aui.get", a, 0, std::to_string(id)); });
    def(h, "حرر", [w, id](VM&, Args&) { if (!w->closed) rpcRaw(*w, "aui.release", "[" + std::to_string(id) + "]"); return Value(); });
    return Value::O(h);
}
inline Value peerObject(std::shared_ptr<Peer> w) {
    auto o = make<Module>("جسر");
    def(o, "استدع", [w](VM&, Args& a) { if (a.empty()) fail("استدع(اسم_الدالة، وسائط...)"); return rpc(w, str(a[0]), a, 1); });
    def(o, "دوال", [w](VM&, Args&) { return auiDecode(rpcRaw(*w, "rpc.list", "[]"), w); });
    def(o, "معلومات", [w](VM&, Args&) { auto d = make<Dict>(); d->set(S("البروتوكول"), S(w->modern ? "1.0" : "0.1")); d->set(S("اللغة"), S(w->language)); return Value::O(d); });
    def(o, "آخر_خطأ", [w](VM&, Args&) { return fromJson(w->lastError); });
    def(o, "مهلة", [w](VM&, Args& a) { arity(a, 1, 1, "مهلة"); double s = number(a[0]); if (s <= 0 || s > 86400) fail("مهلة غير صالحة"); w->timeout = (int)(s * 1000); return Value(); });
    def(o, "أغلق", [w](VM&, Args&) { w->closed = true; w->link.close(); return Value(); });
    return Value::O(o);
}
// ---- المحولات: وصف اللغة في ملف JSON، فلا تتغير النواة عند إضافة لغة ----
inline string envOr(const string& variable, const string& fallback) { string v = variable.empty() ? "" : os::env(variable.c_str()); return v.empty() ? fallback : v; }
inline std::map<string, fs::path> adapters(const std::vector<string>& search, const string& project) {
    std::map<string, fs::path> r; std::vector<fs::path> dirs;
    for (auto& d : search) dirs.push_back(U(d) / U("جسر") / U("محولات"));
    if (!project.empty()) dirs.insert(dirs.begin(), U(project) / U("جسور"));  // محولات المشروع تتقدم
    for (auto& d : dirs) { std::error_code ec; if (!fs::is_directory(d, ec)) continue; for (auto& e : fs::directory_iterator(d)) if (e.path().extension() == ".json") r.emplace(U8(e.path().stem()), e.path()); }
    return r;
}
struct Adapter {
    Value json; fs::path file, host;  // host: مجلد مضيف اللغة
    string tool() const {
#ifdef _WIN32
        string fallback = text(field(json, "أداة_ويندوز")); if (fallback.empty()) fallback = text(field(json, "أداة"));
#else
        string fallback = text(field(json, "أداة"));
#endif
        return envOr(text(field(json, "متغير")), fallback);
    }
};
inline Adapter loadAdapter(const std::map<string, fs::path>& all, const string& name) {
    auto it = all.find(name); if (it == all.end()) { string known; for (auto& a : all) known += (known.empty() ? "" : "، ") + a.first; fail("لا محول للغة \"" + name + "\". المتاح: " + known); }
    Adapter a; a.file = it->second; a.json = fromJson(readFile(U8(a.file)));
    Value h = field(a.json, "مضيف"); a.host = h.is(K::Str) ? a.file.parent_path() / U(text(h)) : a.file.parent_path();
    return a;
}
// المكتبات المثبتة للمشروع (arab حزم) تتقدم على النظام
inline string projectTool(const string& project, const string& language, const string& fallback) {
    if (language == "python" && !project.empty() && os::env("ARAB_PYTHON").empty()) {
        for (auto rel : {"bin/python", "Scripts/python.exe"}) { auto p = U(project) / U(".arab/python") / U(rel); std::error_code ec; if (fs::exists(p, ec)) return U8(p); }
    }
    return fallback;
}
inline std::shared_ptr<Peer> openAdapter(const std::vector<string>& search, const string& project, const string& language, const string& target) {
    Adapter a = loadAdapter(adapters(search, project), language);
    string tool = projectTool(project, language, a.tool()), source = target, stem = U8(U(target).stem());
    std::error_code ec; bool isFile = fs::is_regular_file(U(target), ec); if (isFile) source = U8(fs::absolute(U(target)));
    Value build = field(a.json, "تحضير"); fs::path out;
    auto expand = [&](string s) {
        for (auto& kv : std::vector<std::pair<string, string>>{{"{tool}", tool}, {"{project}", project.empty() ? "." : project}, {"{host}", U8(a.host)}, {"{target}", source}, {"{name}", stem}, {"{out}", U8(out)}})
            for (size_t p = 0; (p = s.find(kv.first, p)) != string::npos; p += kv.second.size()) s.replace(p, kv.first.size(), kv.second);
        return s;
    };
    if (build.is(K::List)) {  // لغات تُترجم: تُبنى مرة وتُخزن ببصمة المصدر والمضيف
        if (!isFile) fail("ملف المصدر غير موجود: " + target);
        string all = readFile(source) + readFile(U8(a.file)) + tool;
        std::vector<fs::path> hostFiles; for (auto& e : fs::directory_iterator(a.host)) if (e.is_regular_file()) hostFiles.push_back(e.path());
        std::sort(hostFiles.begin(), hostFiles.end()); for (auto& f : hostFiles) all += readFile(U8(f));
        fs::path cache = project.empty() ? fs::temp_directory_path() / U("arab-cache") : U(project) / U(".arab/cache");
        out = cache / U(language + "-" + sha256(all).substr(0, 24));
        if (!fs::exists(out / U("جاهز"))) {
            std::cerr << "أبني " << stem << " (" << language << ") لأول مرة، وقد يستغرق دقيقة..." << std::endl;
            fs::remove_all(out); fs::create_directories(out);
            for (auto& step : list(build)->v) {
                if (step.is(K::Dict)) {  // {"انسخ": [من، إلى]}
                    auto& c = list(field(step, "انسخ"))->v; fs::path from = U(expand(str(c.at(0)))), to = U(expand(str(c.at(1)))); fs::create_directories(to.parent_path()); fs::copy_file(from, to, fs::copy_options::overwrite_existing); continue;
                }
                std::vector<string> cmd; for (auto& x : list(step)->v) cmd.push_back(expand(str(x)));
                fs::path log = out / U("build.log"); os::Process p;
                if (!p.start(cmd, U8(out), U8(log))) fail("تعذر تشغيل " + cmd[0] + " (هل " + language + " مثبتة؟)");
                for (int i = 0; p.alive(); ++i) { if (i > 3000) { p.stop(); fail("طال بناء " + language + " أكثر من 5 دقائق"); } std::this_thread::sleep_for(std::chrono::milliseconds(100)); }
                if (p.exitCode()) { string l = readFile(U8(log)); if (l.size() > 3000) l = l.substr(0, 3000); fail("فشل بناء " + stem + " (" + language + "):\n" + l); }
            }
            writeFile(U8(out / U("جاهز")), "1", false);
        }
    }
    std::vector<string> cmd; for (auto& x : list(field(a.json, "تشغيل"))->v) cmd.push_back(expand(str(x)));
    auto w = std::make_shared<Peer>(); w->link.p = std::make_unique<os::Process>();
    if (!w->link.p->start(cmd, "", "")) fail("تعذر تشغيل: " + cmd[0] + " (هل هو مثبت؟)");
    handshake(*w, ""); return w;
}
inline std::shared_ptr<Peer> openCommand(const std::vector<string>& cmd) {
    auto w = std::make_shared<Peer>(); w->link.p = std::make_unique<os::Process>();
    if (!w->link.p->start(cmd, "", "")) fail("تعذر تشغيل: " + cmd[0] + " (هل هو مثبت؟)");
    handshake(*w, ""); return w;
}
inline void bridgeModule(VM&, Module* m) {
    def(m, "افتح", [](VM& vm, Args& a) { arity(a, 2, 2, "افتح"); return peerObject(openAdapter(vm.searchPath, vm.projectRoot, str(a[0]), str(a[1]))); });
    for (auto name : {std::pair<const char*, const char*>{"بايثون", "python"}, {"جافاسكريبت", "javascript"}, {"جافا", "java"}, {"سي_بلس", "cpp"}, {"جو", "go"}, {"رست", "rust"}, {"سي_شارب", "csharp"}}) {
        string lang = name.second;
        def(m, name.first, [lang](VM& vm, Args& a) { arity(a, 1, 1, "جسر"); return peerObject(openAdapter(vm.searchPath, vm.projectRoot, lang, str(a[0]))); });
    }
    def(m, "ملف", [](VM& vm, Args& a) { arity(a, 1, 1, "ملف"); string ext = U8(U(str(a[0])).extension());
        for (auto& ad : adapters(vm.searchPath, vm.projectRoot)) { Value list_ = field(fromJson(readFile(U8(ad.second))), "امتدادات"); if (list_.is(K::List)) for (auto& x : list(list_)->v) if (str(x) == ext) return peerObject(openAdapter(vm.searchPath, vm.projectRoot, ad.first, str(a[0]))); }
        fail("لا محول للامتداد " + ext); });
    def(m, "اللغات", [](VM& vm, Args&) { std::vector<Value> r; for (auto& a : adapters(vm.searchPath, vm.projectRoot)) r.push_back(S(a.first)); return newList(r); });
    def(m, "عملية", [](VM&, Args& a) { arity(a, 1, 1, "عملية"); std::vector<string> args; for (auto& x : list(a[0])->v) args.push_back(str(x)); if (args.empty()) fail("أمر فارغ"); return peerObject(openCommand(args)); });
    def(m, "شبكة", [](VM&, Args& a) {  // عامل بعيد خلف arab جسر-خادم
        require(perms.net, "شبكة"); arity(a, 3, 3, "شبكة");
        addrinfo hints{}, *res = nullptr; hints.ai_socktype = SOCK_STREAM;
        if (getaddrinfo(str(a[0]).c_str(), std::to_string(integer(a[1])).c_str(), &hints, &res)) fail("تعذر العثور على المضيف");
        auto w = std::make_shared<Peer>(); w->link.sock = std::make_unique<Stream>(); w->link.sock->fd = socket(res->ai_family, res->ai_socktype, res->ai_protocol); timeouts(w->link.sock->fd, 20);
        int rc = ::connect(w->link.sock->fd, res->ai_addr, res->ai_addrlen); freeaddrinfo(res); if (rc) fail("تعذر الاتصال بالعامل البعيد");
        handshake(*w, str(a[2])); return peerObject(w);
    });
}
// ---- الاكتشاف: ما المتاح على هذا الجهاز وفي المشروع، وأي مكتبة تناسب الحاجة ----
inline string firstLine(const std::vector<string>& cmd) {
    os::Process p; if (!p.start(cmd, "", "")) return ""; p.closeInput(); string line;
    if (p.readLine(line, 8000) != 1) return "";
    for (int i = 0; i < 300 && p.alive(); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(10));
    return p.alive() || p.exitCode() ? "" : line;
}
inline int discover(const std::vector<string>& search, const std::vector<string>& words) {
    if (words.empty()) {
        std::cout << "لغات الجسر على هذا الجهاز:" << std::endl;
        for (auto& ad : adapters(search, U8(fs::current_path()))) {
            Adapter a = loadAdapter(adapters(search, U8(fs::current_path())), ad.first);
            string version = firstLine({a.tool(), ad.first == "go" ? "version" : "--version"});
            std::cout << "  " << ad.first << ": " << (version.empty() ? "غير مثبتة" : version) << std::endl;
        }
        const std::pair<const char*, const char*> files[] = {{"requirements.txt", "python"}, {"pyproject.toml", "python"}, {"package.json", "javascript"}, {"pom.xml", "java"}, {"build.gradle", "java"}, {"go.mod", "go"}, {"Cargo.toml", "rust"}, {"CMakeLists.txt", "cpp"}, {"حزمة.json", "arab"}};
        bool any = false;
        for (auto& f : files) if (fs::exists(U(f.first))) { if (!any) std::cout << "في هذا المشروع:" << std::endl; any = true; std::cout << "  " << f.first << " -> " << f.second << std::endl; }
        for (auto& e : fs::directory_iterator(".")) if (e.path().extension() == ".csproj") std::cout << "  " << U8(e.path().filename()) << " -> csharp" << std::endl;
        std::cout << "للبحث عن مكتبة: arab اكتشف excel" << std::endl; return 0;
    }
    for (auto& d : search) {
        fs::path p = U(d) / U("فهرس.json"); if (!fs::is_regular_file(p)) continue;
        std::vector<std::pair<int, string>> found;
        Value all = fromJson(readFile(U8(p))); for (auto& e : list(all)->v) {
            int score = 0; for (auto& k : list(field(e, "كلمات"))->v) for (auto w : words) { for (auto& c : w) c = tolower((unsigned char)c); if (str(k) == w) ++score; }
            string lang = text(field(e, "لغة")), pkg = text(field(e, "حزمة"));
            if (score) found.push_back({score, pkg + " (" + lang + "): " + text(field(e, "وصف")) + "\n      arab حزم خارجي " + lang + " " + pkg});
        }
        std::stable_sort(found.begin(), found.end(), [](auto& a, auto& b) { return a.first > b.first; });
        for (auto& f : found) std::cout << "  " << f.second << std::endl;
        if (found.empty()) std::cout << "لا توصية في الفهرس المحلي لهذه الكلمات" << std::endl;
        return found.empty();
    }
    std::cerr << "الفهرس غير موجود" << std::endl; return 1;
}
// ---- البوابة: تجعل أي عامل محلي متاحاً عبر الشبكة برمز سري ----
inline int gateway(int port, const string& token, const std::vector<string>& cmd, bool everywhere) {
    if (token.size() < 16) { std::cerr << "الرمز السري 16 حرفاً على الأقل" << std::endl; return 2; }
    Stream s; s.fd = socket(AF_INET, SOCK_STREAM, 0); os::reuseAddress(s.fd);
    sockaddr_in ad{}; ad.sin_family = AF_INET; ad.sin_port = htons(port); ad.sin_addr.s_addr = htonl(everywhere ? INADDR_ANY : INADDR_LOOPBACK);
    if (bind(s.fd, (sockaddr*)&ad, sizeof ad) || listen(s.fd, 16)) { std::cerr << "تعذر فتح المنفذ " << port << std::endl; return 1; }
    std::cout << "البوابة تعمل على المنفذ " << port << std::endl;
    std::atomic<int> active{0};
    for (;;) {
        int fd = (int)accept(s.fd, nullptr, nullptr); if (fd < 0) continue;
        if (active >= 32) { os::closeSocket(fd); continue; }
        ++active;
        std::thread([fd, token, cmd, &active] {  // لكل اتصال عامل خاص به: لا تتشارك الجلسات حالة
            struct Done { std::atomic<int>& a; ~Done() { releaseGc(); --a; } } done{active};
            try {
                Link client; client.sock = std::make_unique<Stream>(); client.sock->fd = fd; timeouts(fd, 20);
                string line; client.limit = 8192; if (client.readLine(line, 10000) != 1 || line.size() > 8192) return;  // قبل المصادقة: سطر صغير فقط
                client.limit = 16u << 20;
                Value hello = fromJson(line), params = field(hello, "params");
                bool ok = text(field(hello, "method")) == "aui.hello" && params.is(K::List) && !list(params)->v.empty() && sameSecret(sha256(text(field(list(params)->v[0], "token"))), sha256(token));
                if (!ok) { std::this_thread::sleep_for(std::chrono::milliseconds(500)); client.write("{\"jsonrpc\": \"2.0\", \"id\": " + toJson(field(hello, "id")) + ", \"error\": {\"code\": -32001, \"message\": \"unauthorized\"}}\n"); return; }
                os::Process w; if (!w.start(cmd, "", "")) return;
                auto forward = [&](const string& request) {
                    if (!w.write(request + "\n")) return false;
                    Value id = field(fromJson(request), "id"); string reply;
                    for (;;) { if (w.readLine(reply, 3600000) != 1) return false; if (reply.empty() || reply[0] != '{') { std::cerr << reply << std::endl; continue; } if (toJson(field(fromJson(reply), "id")) == toJson(id)) break; }
                    return client.write(reply + "\n");
                };
                // المصافحة تُمرر دون الرمز
                if (!forward("{\"jsonrpc\": \"2.0\", \"id\": " + toJson(field(hello, "id")) + ", \"method\": \"aui.hello\", \"params\": [{\"protocol\": \"1.0\"}]}")) return;
                for (;;) { int r = client.readLine(line, 3600000); if (r != 1 || !forward(line)) return; }
            } catch (ArabError&) {} catch (std::exception&) {}
        }).detach();
    }
}
// فاحص التوافق: أي برنامج ينجح فيه يصلح عاملاً
inline int conformance(const std::vector<string>& args) {
    os::Process w; if (!w.start(args, "", "")) { std::cerr << "تعذر تشغيل العامل" << std::endl; return 1; }
    int failed = 0, passed = 0;
    auto check = [&](const char* name, bool ok) { std::cout << (ok ? "نجح: " : "فشل: ") << name << std::endl; ok ? ++passed : ++failed; };
    auto ask = [&](const string& send, int id) { if (!w.write(send + "\n")) return Value(); string line; while (w.readLine(line, 30000) == 1) { if (line.empty() || line[0] != '{') continue; try { Value m = fromJson(line); Value got = field(m, "id"); if (got.t == T::Int && got.i == id) return m; } catch (ArabError&) {} } return Value(); };
    auto req = [](int id, const string& method, const string& params) { return "{\"jsonrpc\": \"2.0\", \"id\": " + std::to_string(id) + ", \"method\": \"" + method + "\", \"params\": " + params + "}"; };
    Value r = ask(req(1, "aui.hello", "[{\"protocol\": \"1.0\"}]"), 1); bool modern = text(field(field(r, "result"), "protocol")).rfind("1.", 0) == 0;
    check("المصافحة aui.hello (1.0)", modern);
    r = ask(req(2, "rpc.list", "[]"), 2); check("rpc.list يعيد قائمة", field(r, "result").is(K::List));
    r = ask(req(3, "__غير_موجودة__", "[]"), 3); check("دالة مجهولة تعيد error برمز ورسالة", field(field(r, "error"), "code").t == T::Int && field(field(r, "error"), "message").is(K::Str));
    r = ask("هذا ليس JSON\n" + req(4, "rpc.list", "[]"), 4); check("السطر التالف لا يوقف العامل", field(r, "result").is(K::List));
    r = ask(req(5, "aui.call", "[987654, \"x\"]"), 5); check("مرجع مجهول يعيد error", field(r, "error").is(K::Dict));
    w.closeInput(); for (int i = 0; i < 500 && w.alive(); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(10));
    check("ينتهي عند إغلاق الدخل", !w.alive());
    std::cout << passed << " ناجحة، " << failed << " فاشلة" << std::endl; return failed ? 1 : 0;
}
}
