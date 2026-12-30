// ARAB 2 — واجهة الأوامر
#include <map>
#include <sstream>
#include "parallel.hpp"
#include "typecheck.hpp"
#include "tools.hpp"
#include "dap.hpp"
#include "bridge.hpp"

namespace arab { thread_local GC* threadGc = nullptr; }
using namespace arab;
static const char* VERSION = "2.4.0";
static const string MAGIC = "\nARAB2PAY";

static string selfPath() { return os::selfPath(); }
static void setup(VM& vm) {
    installBuiltins(vm);
    { std::stringstream s(os::env("ARAB_PATH")); string d;
#ifdef _WIN32
      const char separator = ';';
#else
      const char separator = ':';
#endif
      while (std::getline(s, d, separator)) if (!d.empty()) vm.searchPath.push_back(d); }
    auto self = U(selfPath()).parent_path();
    vm.searchPath.push_back(U8(self / "lib")); vm.searchPath.push_back(U8(self.parent_path() / "lib"));
    if (long v = std::atol(os::env("ARAB_MAX_MB").c_str()); v > 0) gc.limit = (size_t)v << 20;
}
static int report(const ArabError& e) {
    std::cout.flush();
    std::cerr << "خطأ في السطر " << e.line << ": " << e.msg << "\nالملف: " << e.file;
    if (!e.trace.empty()) std::cerr << "\nتسلسل النداءات:" << e.trace;
    std::cerr << std::endl; return 1;
}
static long timeoutSeconds = 0;
static int runSource(const string& source, const string& file, std::vector<string> args) {
    VM vm; setup(vm); vm.argv = std::move(args);
    auto m = make<Module>("الرئيسي"); vm.modules[file] = m;
    { std::error_code ec; auto c = fs::canonical(U(file), ec); if (!ec) vm.mainFile = U8(c); }
    if (timeoutSeconds > 0)  // مراقب يشمل كل الخيوط وحالات الانتظار
        std::thread([] { std::this_thread::sleep_for(std::chrono::seconds(timeoutSeconds)); std::cerr << "انتهت مهلة التنفيذ" << std::endl; std::_Exit(1); }).detach();
    { std::error_code ec; auto p = U(file).parent_path(); if (fs::is_directory(p, ec)) vm.projectRoot = U8(p); }
    try { vm.execute(source, file, m); vm.settleAll(); joinTasks(); return 0; }
    catch (ArabError& e) { int r = report(e); std::cout.flush(); if (running) std::_Exit(r); joinTasks(); return r; }
    catch (std::exception& e) { std::cout.flush(); std::cerr << "خطأ: " << e.what() << std::endl; return 1; }
}
static int runFile(const string& path, std::vector<string> args) {
    string src; try { src = readFile(path); } catch (ArabError& e) { std::cerr << e.msg << std::endl; return 1; }
    return runSource(src, U8(fs::absolute(U(path))), std::move(args));
}
// التشخيص الموحد: يستعمله الأمر افحص وخادم اللغة
struct Report { std::vector<Diag> errors, warnings; };
static Report diagnose(const string& src, const string& path) {
    Report r;
    try {
        VM vm; setup(vm); Program prog; auto m = make<Module>("فحص");
        Compiler c(prog, m, builtinNames(vm)); c.compile(src, path);
        for (auto& w : c.warnings) r.warnings.push_back({w.second, "الاسم \"" + w.first + "\" غير معرّف"});
        TypeChecker t; P ast = Parser(lex(src)).program(); t.check(ast.get()); r.errors = t.errors;
    } catch (CompileError& e) { r.errors.push_back({e.line, e.what()}); }
    catch (ArabError& e) { r.errors.push_back({1, e.msg}); }
    catch (std::exception& e) { r.errors.push_back({1, e.what()}); }
    return r;
}
static string diagJson(const std::vector<Diag>& v) {
    string r; for (auto& d : v) r += (r.empty() ? "" : ", ") + ("{\"سطر\": " + std::to_string(d.line) + ", \"رسالة\": " + toJson(S(d.msg)) + "}");
    return "[" + r + "]";
}
static int check(const string& path) {
    string src;
    try { if (path == "-") { std::ostringstream s; s << std::cin.rdbuf(); src = s.str(); } else src = readFile(path); }
    catch (ArabError& e) { std::cerr << e.msg << std::endl; return 1; }
    Report r = diagnose(src, path);
    std::cout << "{\"أخطاء\": " << diagJson(r.errors) << ", \"تحذيرات\": " << diagJson(r.warnings) << "}" << std::endl;
    return r.errors.empty() ? 0 : 1;
}
static int test(const string& dir) {
    std::vector<string> files;
    for (auto it = fs::recursive_directory_iterator(U(dir)); it != fs::recursive_directory_iterator(); ++it) {
        auto n = U8(it->path().filename());
        if (it->is_directory() && (n[0] == '.' || n == "حزم")) { it.disable_recursion_pending(); continue; }  // لا تُختبر النسخ المخفية ولا الحزم
        if (it->path().extension() == ".arab" && n.rfind("اختبار_", 0) == 0) files.push_back(U8(it->path()));
    }
    std::sort(files.begin(), files.end()); int failed = 0;
    for (auto& f : files) { bool ok = runFile(f, {}) == 0; failed += !ok; std::cout << (ok ? "نجح: " : "فشل: ") << U8(U(f).filename()) << std::endl; }
    std::cout << "الملفات: " << files.size() << "، الفاشلة: " << failed << std::endl;
    return failed || files.empty();
}
// يبني ملفاً تنفيذياً مستقلاً = الآلة الافتراضية + مصدر البرنامج ووحداته
static void gather(VM& vm, const string& source, const string& dir, std::map<string, string>& out) {
    Program prog; auto m = make<Module>("بناء");
    Compiler(prog, m, builtinNames(vm)).compile(source, "بناء");
    for (auto& p : prog.protos) for (auto& in : p->code) if (in.op == Op::IMPORT) {
        string name = static_cast<Str*>(p->consts[in.a].o)->s;
        auto probe = make<Module>(name); if (out.count(name) || nativeModule(vm, probe, name)) continue;
        std::vector<string> dirs{dir}; dirs.insert(dirs.end(), vm.searchPath.begin(), vm.searchPath.end()); bool found = false;
        for (auto& d : dirs) { for (const char* ext : {".arab", ".يمن", ".خالد"}) { auto f = U(d) / U(name + ext); if (fs::is_regular_file(f)) { out[name] = readFile(U8(f)); gather(vm, out[name], U8(f.parent_path()), out); found = true; break; } } if (found) break; }
        if (!found) fail("وحدة غير موجودة: " + name);
    }
}
static void put(string& o, const string& s) { uint64_t n = s.size(); o.append((const char*)&n, 8); o += s; }
static int build(const string& path, string out) {
#ifdef _WIN32
    if (out.size() < 4 || out.compare(out.size() - 4, 4, ".exe")) out += ".exe";
#endif
    try {
        VM vm; setup(vm); string src = readFile(path); std::map<string, string> mods;
        gather(vm, src, U8(fs::absolute(U(path)).parent_path()), mods);
        string payload; put(payload, src); for (auto& m : mods) { put(payload, m.first); put(payload, m.second); }
        if (fs::exists(U(out)) && fs::equivalent(U(out), U(path))) fail("لا يمكن الكتابة فوق المصدر");
        string exe = readFile(selfPath()); uint64_t n = payload.size();
        exe += payload; exe.append((const char*)&n, 8); exe += MAGIC;
        writeFile(out, exe, false); fs::permissions(U(out), fs::perms::owner_all | fs::perms::group_read | fs::perms::group_exec | fs::perms::others_read | fs::perms::others_exec);
        std::cout << "بُني: " << out << " (وحدات: " << mods.size() << ")" << std::endl; return 0;
    } catch (CompileError& e) { std::cerr << "خطأ ترجمة في السطر " << e.line << ": " << e.what() << std::endl; }
    catch (ArabError& e) { std::cerr << e.msg << std::endl; }
    catch (std::exception& e) { std::cerr << e.what() << std::endl; }
    return 1;
}
static bool payload(string& source) {
    std::ifstream f(U(selfPath()), std::ios::binary); if (!f) return false;
    f.seekg(0, std::ios::end); long long size = f.tellg(); if (size < 17) return false;
    char tail[17]; f.seekg(size - 17); f.read(tail, 17);
    if (string(tail + 8, 9) != MAGIC) return false;
    uint64_t n; std::memcpy(&n, tail, 8); if (n > (uint64_t)size - 17) return false;
    string data(n, 0); f.seekg(size - 17 - (long long)n); f.read(data.data(), n);
    size_t p = 0; auto get = [&](string& s) { uint64_t k; if (p + 8 > data.size()) return false; std::memcpy(&k, data.data() + p, 8); p += 8; if (k > data.size() - p) return false; s = data.substr(p, k); p += k; return true; };
    if (!get(source)) return false;
    string name, body; while (get(name) && get(body)) embedded[name] = body;
    return true;
}
// خادم اللغة (LSP): تشخيص فوري لأي محرر يدعم البروتوكول
static void lspSend(const string& body) { std::cout << "Content-Length: " << body.size() << "\r\n\r\n" << body << std::flush; }
static int lsp() {
    string header; std::map<string, string> docs;
    for (;;) {
        size_t len = 0;
        while (std::getline(std::cin, header) && header != "\r" && !header.empty()) if (header.rfind("Content-Length:", 0) == 0) len = std::strtoul(header.c_str() + 15, nullptr, 10);
        if (!std::cin || !len || len > (16u << 20)) return 0;
        string body(len, 0); std::cin.read(body.data(), len);
        try {
            auto at = [](Value v, const char* k) { if (!v.is(K::Dict)) return Value(); auto x = static_cast<Dict*>(v.o)->find(S(k)); return x ? *x : Value(); };
            Value msg = fromJson(body), id = at(msg, "id"), method = at(msg, "method"), params = at(msg, "params");
            string m = method.is(K::Str) ? str(method) : "";
            auto reply = [&](const string& result) { lspSend("{\"jsonrpc\": \"2.0\", \"id\": " + toJson(id) + ", " + result + "}"); };
            if (m == "initialize") reply("\"result\": {\"capabilities\": {\"textDocumentSync\": 1, \"documentFormattingProvider\": true, \"completionProvider\": {}}}");
            else if (m == "textDocument/formatting") {
                string uri = show(at(at(params, "textDocument"), "uri")); string edits;
                try { const string& src = docs.at(uri); string f = format(src); size_t lines = std::count(src.begin(), src.end(), '\n') + 1;
                    if (f != src) edits = "{\"range\": {\"start\": {\"line\": 0, \"character\": 0}, \"end\": {\"line\": " + std::to_string(lines) + ", \"character\": 0}}, \"newText\": " + toJson(S(f)) + "}"; } catch (std::exception&) {} catch (ArabError&) {}
                reply("\"result\": [" + edits + "]");
            } else if (m == "textDocument/completion") {
                std::set<string> words = {"دالة", "أرجع", "إذا", "وإلا", "طالما", "لكل", "في", "صنف", "يرث", "ينفذ", "واجهة", "استورد", "حاول", "التقط", "أخيرا", "ارم", "أنتج", "ثابت", "خارجي", "اجعل", "طابق", "حالة", "غير_متزامن", "انتظر", "صحيح", "خطأ", "فارغ",
                    "اطبع", "اسأل", "طول", "نوع", "مدى", "قائمة", "نص", "عدد", "مبلغ", "فرز", "تأكد", "الملفات", "الشبكات", "قواعد_البيانات", "أحداث", "توازي", "جيسون", "الرياضيات", "الزمن", "النصوص", "العشوائية"};
                try { for (auto& t : lex(docs.at(show(at(at(params, "textDocument"), "uri"))))) if (t.t == Tk::Name) words.insert(t.s); } catch (std::exception&) {}
                string items; for (auto& w : words) items += (items.empty() ? "" : ", ") + ("{\"label\": " + toJson(S(w)) + "}");
                reply("\"result\": [" + items + "]");
            }
            else if (m == "shutdown") reply("\"result\": null");
            else if (m == "exit") return 0;
            else if (m == "textDocument/didOpen" || m == "textDocument/didChange") {
                Value doc = at(params, "textDocument"), text = at(doc, "text");
                if (m == "textDocument/didChange") { Value ch = at(params, "contentChanges"); if (ch.is(K::List) && !list(ch)->v.empty()) text = at(list(ch)->v.back(), "text"); }
                Value uri = at(doc, "uri"); if (!text.is(K::Str) || !uri.is(K::Str)) continue;
                docs[str(uri)] = str(text);
                Report r = diagnose(str(text), str(uri)); string items;
                auto add = [&](const std::vector<Diag>& v, int severity) { for (auto& d : v) { string line = std::to_string(std::max(0, d.line - 1));
                    items += (items.empty() ? "" : ", ") + ("{\"range\": {\"start\": {\"line\": " + line + ", \"character\": 0}, \"end\": {\"line\": " + line + ", \"character\": 1000}}, \"severity\": " + std::to_string(severity) + ", \"source\": \"arab\", \"message\": " + toJson(S(d.msg)) + "}"); } };
                add(r.errors, 1); add(r.warnings, 2);
                lspSend("{\"jsonrpc\": \"2.0\", \"method\": \"textDocument/publishDiagnostics\", \"params\": {\"uri\": " + toJson(uri) + ", \"diagnostics\": [" + items + "]}}");
            } else if (id.t != T::Nil) reply("\"error\": {\"code\": -32601, \"message\": \"غير مدعوم\"}");
        } catch (ArabError& e) { std::cerr << e.msg << std::endl; }
    }
}
static int dap() {
    Dap d(std::cout.rdbuf()); DapOutput capture(d); Value m; bool configured = false, launched = false;
    std::vector<std::string> args;
    while (!(configured && launched) && d.read(m)) {
        string c = Dap::text(Dap::get(m, "command")); Value a = Dap::get(m, "arguments");
        if (c == "initialize") { d.respond(m, "{\"supportsConfigurationDoneRequest\": true, \"supportsEvaluateForHovers\": true}"); d.event("initialized"); }
        else if (c == "launch") {
            d.program = Dap::text(Dap::get(a, "program")); d.stopOnEntry = truth(Dap::get(a, "stopOnEntry"));
            Value list_ = Dap::get(a, "args"); if (list_.is(K::List)) for (auto& x : list(list_)->v) args.push_back(show(x));
            d.respond(m); launched = true;
        } else if (c == "configurationDone") { d.respond(m); configured = true; }
        else d.handle(m);
    }
    if (!launched) return 0;
    int code = 0;
    {
        VM vm; setup(vm); vm.argv = args; d.vm = &vm; std::cout.rdbuf(&capture);
        try {
            string src = readFile(d.program); auto mod = make<Module>("الرئيسي"); vm.modules[d.program] = mod;
            vm.projectRoot = U8(U(d.program).parent_path()); vm.debug = [&d](VM& v, const Ins& in) { d.step(v, in); };
            vm.execute(src, d.program, mod); vm.settleAll(); joinTasks();
        } catch (ArabError& e) { code = 1; std::cout.flush(); d.event("output", "{\"category\": \"stderr\", \"output\": " + Dap::q("خطأ في السطر " + std::to_string(e.line) + ": " + e.msg + "\n") + "}"); }
        std::cout.flush(); std::cout.rdbuf(d.original);
    }
    d.event("exited", "{\"exitCode\": " + std::to_string(code) + "}"); d.event("terminated");
    while (d.read(m)) { d.vm = nullptr; d.handle(m); }
    return 0;
}
// يبني مشروعاً من وصف النية بتشغيل المولد المكتوب بلغة عرب
static int intent(const string& spec, const string& out, bool force) {
    VM probe; setup(probe);
    for (auto& d : probe.searchPath) {
        if (!fs::is_regular_file(U(d) / U("نية.arab")) || !fs::is_directory(U(d) / U("قوالب"))) continue;
        string driver = "استورد نية\nحاول:\n    أ = وسائط_البرنامج()\n    نية.ابن_مشروع(أ[0], أ[1], أ[2], أ[3] == \"1\")\nالتقط خ:\n    اطبع(\"خطأ:\", خ)\n    ارم \"لم يُبنَ المشروع\"\n";
        VM vm; setup(vm); vm.searchPath.insert(vm.searchPath.begin(), d); vm.argv = {spec, out, U8(U(d) / U("قوالب")), force ? "1" : "0"};
        auto m = make<Module>("الرئيسي"); vm.modules["<نية>"] = m;
        try { vm.execute(driver, "<نية>", m); } catch (ArabError& e) { std::cout.flush(); std::cerr << e.msg << std::endl; return 1; }
        // المشروع الناتج يجب أن يجتاز الفحص (يشمل شروطك المكتوبة في ملف النية)
        for (const char* f : {"مخطط.arab", "محرك.arab", "رئيسي.arab", "قواعد.arab", "مستخدم.arab"}) {
            string path = U8(U(out) / U(f)); Report r = diagnose(readFile(path), path);
            if (!r.errors.empty() || !r.warnings.empty()) { const Diag& x = r.errors.empty() ? r.warnings[0] : r.errors[0]; std::cerr << "خطأ في " << f << " سطر " << x.line << ": " << x.msg << " (راجع الشروط في ملف النية)" << std::endl; return 1; }
        }
        std::cout << "بُني المشروع في " << out << "\nشغّله من داخله: arab شغل رئيسي.arab  ثم: arab اختبر ." << std::endl;
        return 0;
    }
    std::cerr << "مولد النية غير موجود في مجلد lib" << std::endl; return 1;
}
// السجل الفعلي للخدمات كما يراه المحرك (لا كما تصفه الوثائق)
static int registry() {
    VM vm; setup(vm);
    auto names = [](const std::vector<string>& v) { string r; for (auto& x : v) r += (r.empty() ? "" : ", ") + toJson(S(x)); return "[" + r + "]"; };
    std::vector<string> builtins; for (auto& b : vm.builtins) builtins.push_back(b.first); std::sort(builtins.begin(), builtins.end());
    string modules;
    for (const char* name : {"الرياضيات", "العشوائية", "الزمن", "الملفات", "النصوص", "جيسون", "الشبكات", "قواعد_البيانات", "أحداث", "توازي", "جسر", "أمان"}) {
        auto m = make<Module>(name); vm.temps.push_back(Value::O(m));
        if (!nativeModule(vm, m, name)) continue;
        std::vector<string> f; for (size_t i = 0; i < m->names.size(); ++i) if (m->vals[i].is(K::Native)) f.push_back(m->names[i]);
        modules += (modules.empty() ? "" : ", ") + toJson(S(name)) + ": " + names(f);
    }
    std::vector<string> bridges; for (auto& a : adapters(vm.searchPath, "")) bridges.push_back(a.first);
    std::cout << "{\"الإصدار\": " << toJson(S(VERSION)) << ", \"مدمجة\": " << names(builtins) << ", \"مكتبات\": {" << modules << "}, \"محولات\": " << names(bridges) << "}" << std::endl;
    return 0;
}
static int repl() {
    std::cout << "عرب " << VERSION << " — سطر فارغ ينفذ الكتلة، \"خروج\" للخروج" << std::endl;
    VM vm; setup(vm); auto m = make<Module>("تفاعلي"); vm.modules["<تفاعلي>"] = m;
    string block, line;
    while (std::cout << (block.empty() ? "عرب> " : "...  ") << std::flush, std::getline(std::cin, line)) {
        if (block.empty() && line == "خروج") break;
        bool opens = !line.empty() && line.back() == ':';
        if (!line.empty()) block += line + "\n";
        if (!line.empty() && (opens || line[0] == ' ' || line[0] == '\t')) continue;
        if (block.empty()) continue;
        try { vm.execute(block, "<تفاعلي>", m); vm.settleAll(); } catch (ArabError& e) { report(e); vm.frames.clear(); vm.stack.clear(); vm.temps.clear(); vm.failed.clear(); vm.nesting = 0; }
        block.clear();
    }
    return 0;
}
int main(int argc, char** argv) {
    os::startup();
#ifndef _WIN32
    std::signal(SIGPIPE, SIG_IGN);
#endif
    std::vector<string> a = os::arguments(argc, argv);
    string source; if (payload(source)) return runSource(source, "<برنامج مبني>", a);
    // خيارات العزل تسبق الأمر: --معزول --اسمح=ملفات,شبكة,قواعد,توازي --مهلة=ثوان
    while (!a.empty() && a[0].rfind("--", 0) == 0 && a[0] != "--version") {
        string o = a[0]; a.erase(a.begin());
        if (o == "--معزول") perms = {false, false, false, false, false};
        else if (o.rfind("--اسمح=", 0) == 0) { std::stringstream s(o.substr(o.find('=') + 1)); string x; while (std::getline(s, x, ',')) {
            if (x == "ملفات") perms.files = true; else if (x == "شبكة") perms.net = true; else if (x == "قواعد") perms.db = true; else if (x == "توازي") perms.tasks = true; else if (x == "جسر") perms.bridge = true; else { std::cerr << "صلاحية مجهولة: " << x << std::endl; return 2; } } }
        else if (o.rfind("--مهلة=", 0) == 0) timeoutSeconds = std::atol(o.substr(o.find('=') + 1).c_str());
        else { std::cerr << "خيار مجهول: " << o << std::endl; return 2; }
    }
    string c = a.empty() ? "" : a[0];
    try {
        if ((c == "شغل" || c == "run") && a.size() >= 2) return runFile(a[1], {a.begin() + 2, a.end()});
        if ((c == "افحص" || c == "check") && a.size() == 2) return check(a[1]);
        if ((c == "اختبر" || c == "test") && a.size() == 2) return test(a[1]);
        if ((c == "ابن" || c == "build") && a.size() == 3) return build(a[1], a[2]);
        if (c == "تفاعلي" || c == "repl") return repl();
        if (c == "منظومة" && a.size() >= 2) { long seconds = 0; if (a.size() > 2 && a[2].rfind("--مدة=", 0) == 0) seconds = std::atol(a[2].substr(a[2].find('=') + 1).c_str()); return orchestrate(a[1], seconds); }
        if (c == "mcp") return mcp(selfPath());
        if (c == "سجل") return registry();
        if (c == "اكتشف") { VM vm; setup(vm); return discover(vm.searchPath, {a.begin() + 1, a.end()}); }
        if (c == "توافق" && a.size() >= 2) return conformance({a.begin() + 1, a.end()});
        if (c == "جسر-خادم" && a.size() >= 4) {  // المنفذ ثم [--للجميع] ثم -- الأمر؛ الرمز من ARAB_TOKEN
            size_t i = 2; bool everywhere = a[i] == "--للجميع"; if (everywhere) ++i; if (i < a.size() && a[i] == "--") ++i;
            if (i >= a.size()) return 2; return gateway(std::atoi(a[1].c_str()), os::env("ARAB_TOKEN"), {a.begin() + i, a.end()}, everywhere); }
        if ((c == "نية" || c == "intent") && a.size() >= 3) return intent(a[1], a[2], a.size() > 3 && a[3] == "--قسري");
        if (c == "lsp" || c == "خادم_اللغة") return lsp();
        if (c == "dap" || c == "منقح") return dap();
        if (c == "حزم" || c == "pkg") { VM vm; return packages({a.begin() + 1, a.end()}); }
        if ((c == "نسق" || c == "fmt") && a.size() >= 2) { string s = readFile(a[1]), f = format(s); if (a.size() > 2 && a[2] == "--تحقق") return f != s; if (f != s) writeFile(a[1], f, false); return 0; }
        if (c == "--version" || c == "الإصدار") { std::cout << VERSION << std::endl; return 0; }
        if (a.size() >= 1 && c.size() > 5 && c.substr(c.size() - 5) == ".arab") return runFile(c, {a.begin() + 1, a.end()});
    } catch (ArabError& e) { std::cerr << "خطأ: " << e.msg << std::endl; return 1; }
    catch (CompileError& e) { std::cerr << "خطأ في السطر " << e.line << ": " << e.what() << std::endl; return 1; }
    catch (std::exception& e) { std::cerr << "خطأ: " << e.what() << std::endl; return 1; }
    std::cerr << "عرب " << VERSION << "\nالاستخدام:\n  arab شغل ملف.arab [وسائط]\n  arab افحص ملف.arab\n  arab اختبر مجلد\n  arab ابن ملف.arab برنامج\n  arab تفاعلي\n  arab منظومة ملف.json [--مدة=ثوان]\n  arab توافق <أمر العامل...>\n  arab جسر-خادم <منفذ> -- <أمر العامل>   (الرمز في ARAB_TOKEN)\n  arab mcp\n  arab سجل\n  arab اكتشف [كلمات]\n  arab نية وصف.نية مجلد [--قسري]\n  arab نسق ملف.arab [--تحقق]\n  arab حزم ...\n  arab خادم_اللغة\n  arab منقح   (بروتوكول DAP للمحررات)\nالعزل: --معزول --اسمح=ملفات,شبكة,قواعد,توازي --مهلة=ثوان\n";
    return 2;
}
