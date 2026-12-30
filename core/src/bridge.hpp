// ARAB 2 — الجسر (AUI 0.1): JSON-RPC 2.0 سطراً بسطر عبر stdio، مشغل المنظومة، وخادم MCP
#pragma once
#include <atomic>
#include <csignal>
#include <map>
#include <set>
#include "aui.hpp"

namespace arab {
// ---- مشغل المنظومة: خدمات بأي لغة من ملف واحد ----
inline std::atomic<bool> stopping{false};
inline int orchestrate(const string& path, long seconds) {
    struct Service { std::vector<string> command, after; string dir, health; int restarts = 3, used = 0; bool once = false, finished = false; std::unique_ptr<os::Process> p; };
    std::map<string, Service> services; std::vector<string> order;
    try {
        Value root = fromJson(readFile(path)); Value list_ = field(root, "خدمات");
        if (!list_.is(K::Dict)) fail("الملف يحتاج قسم \"خدمات\"");
        fs::path base = fs::absolute(U(path)).parent_path();
        auto strings = [](const Value& v) { std::vector<string> r; if (v.is(K::List)) for (auto& x : list(v)->v) r.push_back(str(x)); return r; };
        for (auto& e : static_cast<Dict*>(list_.o)->items) if (e.live) {
            string name = str(e.k); if (name.empty() || name.find_first_of("/\\.") != string::npos) fail("اسم خدمة غير صالح: " + name);
            Service& s = services[name]; s.command = strings(field(e.v, "أمر")); if (s.command.empty()) fail("الخدمة " + name + " بلا \"أمر\"");
            Value d = field(e.v, "مجلد"); s.dir = U8(d.is(K::Str) ? base / U(str(d)) : base);
            s.after = strings(field(e.v, "يعتمد_على"));
            Value h = field(e.v, "صحة"); if (h.is(K::Str)) s.health = str(h);
            Value n = field(e.v, "إعادة"); if (n.t == T::Int) s.restarts = (int)n.i;
            s.once = truth(field(e.v, "مرة"));
        }
        std::set<string> done, busy;
        std::function<void(const string&)> visit = [&](const string& n) {
            if (done.count(n)) return; if (!services.count(n)) fail("اعتماد على خدمة غير معرّفة: " + n); if (busy.count(n)) fail("اعتماد دائري عند " + n);
            busy.insert(n); for (auto& d : services[n].after) visit(d); done.insert(n); order.push_back(n); };
        for (auto& s : services) visit(s.first);
        fs::path logs = base / U("سجلات"); fs::create_directories(logs);
        std::signal(SIGINT, [](int) { stopping = true; }); std::signal(SIGTERM, [](int) { stopping = true; });
        auto launch = [&](const string& n) {
            Service& s = services[n]; s.p = std::make_unique<os::Process>();
            std::vector<string> cmd = s.command; if (cmd[0] == "arab") cmd[0] = os::selfPath();
            else if (cmd[0] == "python" || cmd[0] == "python3") cmd[0] = envOr("ARAB_PYTHON", loadAdapter(adapters({U8(U(os::selfPath()).parent_path() / U("lib"))}, ""), "python").tool());  // الملف نفسه يعمل على كل الأنظمة
            else if (cmd[0] == "node") cmd[0] = envOr("ARAB_NODE", "node");
            if (!s.p->start(cmd, s.dir, U8(logs / U(n + ".log")))) fail("تعذر تشغيل الخدمة " + n + ": " + cmd[0]);
        };
        auto stopAll = [&] { for (size_t i = order.size(); i--;) if (services[order[i]].p) services[order[i]].p->stop(); };
        try {
            for (auto& n : order) {
                launch(n); Service& s = services[n]; std::cout << "بدأت: " << n << std::endl;
                if (s.once) { while (s.p->alive() && !stopping) std::this_thread::sleep_for(std::chrono::milliseconds(50)); if (s.p->exitCode()) fail("فشلت المهمة " + n + " (راجع سجلات/" + n + ".log)"); s.finished = true; std::cout << "اكتملت: " << n << std::endl; continue; }
                if (s.health.empty()) continue;
                bool ok = false;
                for (int i = 0; i < 100 && !ok && !stopping && s.p->alive(); ++i) { try { ok = httpCall("GET", s.health).code < 400; } catch (ArabError&) {} if (!ok) std::this_thread::sleep_for(std::chrono::milliseconds(200)); }
                if (!ok) fail("الخدمة " + n + " لم تصبح سليمة (راجع سجلات/" + n + ".log)");
                std::cout << "سليمة: " << n << std::endl;
            }
            auto start = std::chrono::steady_clock::now();
            while (!stopping && (!seconds || std::chrono::steady_clock::now() - start < std::chrono::seconds(seconds))) {
                bool running = false;
                for (auto& n : order) {
                    Service& s = services[n]; if (s.finished) continue;
                    if (s.p->alive()) { running = true; continue; }
                    int code = s.p->exitCode();
                    if (!code) { s.finished = true; std::cout << "انتهت: " << n << std::endl; continue; }
                    if (s.used >= s.restarts) fail("الخدمة " + n + " تعطلت " + std::to_string(s.used + 1) + " مرات (رمز " + std::to_string(code) + ")");
                    ++s.used; std::cout << "تعطلت " << n << " (رمز " << code << ")، إعادة التشغيل " << s.used << std::endl; launch(n); running = true;
                }
                if (!running) break;
                std::this_thread::sleep_for(std::chrono::milliseconds(200));
            }
        } catch (...) { stopAll(); throw; }
        stopAll(); std::cout << "أُوقفت المنظومة" << std::endl; return 0;
    } catch (ArabError& e) { std::cout.flush(); std::cerr << "خطأ: " << e.msg << std::endl; return 1; }
}
// ---- خادم MCP: يتيح لأي مساعد ذكي فحص شيفرة عرب وتشغيلها معزولة وبناء المشاريع ----
inline int mcp(const string& self) {
    const string versions = "[\"2026-07-28\", \"2025-11-25\"]";
    auto q = [](const string& s) { return toJson(S(s)); };
    auto tool_ = [&](const string& name, const string& description, const string& args) {
        string props, req; std::stringstream s(args); string x; while (std::getline(s, x, ',')) { props += (props.empty() ? "" : ", ") + q(x) + ": {\"type\": \"string\"}"; req += (req.empty() ? "" : ", ") + q(x); }
        return "{\"name\": " + q(name) + ", \"description\": " + q(description) + ", \"inputSchema\": {\"type\": \"object\", \"properties\": {" + props + "}, \"required\": [" + req + "]}}"; };
    const string tools = tool_("arab_check", "Check ARAB (Arabic programming language) source code for syntax and type errors.", "code") + ", " +
        tool_("arab_run", "Run ARAB code in a sandbox: no files, network, database or processes; 10 second limit.", "code") + ", " +
        tool_("arab_build_project", "Build a full project (database, REST API, web page, tests) from an ARAB intent spec into a new folder under the current directory.", "spec,folder") + ", " +
        tool_("arab_reference", "Short reference of ARAB syntax and of the intent spec format.", "");
    auto runSelf = [&](std::vector<string> args) {
        os::Process p; args.insert(args.begin(), self); if (!p.start(args, "", "")) return std::pair<int, string>{1, "تعذر التشغيل"};
        p.closeInput(); auto end = std::chrono::steady_clock::now() + std::chrono::seconds(60);
        while (std::chrono::steady_clock::now() < end && p.buffer.size() < 100000) if (p.fill(100) < 0) break;
        for (int i = 0; i < 100 && p.alive(); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(10));
        int code = p.alive() ? 1 : p.exitCode(); return std::pair<int, string>{code, p.buffer.substr(0, 100000)}; };
    auto valid = [](string s) { for (size_t i = 0; i < s.size();) { try { int n; decode(s, i, n); i += n; } catch (std::exception&) { s.erase(i); break; } } return s; };
    string line;
    while (std::getline(std::cin, line)) {
        if (line.size() > (4u << 20)) continue;
        try {
            Value m = fromJson(line); Value id = field(m, "id"), method = field(m, "method"), params = field(m, "params");
            if (id.t == T::Nil || !method.is(K::Str)) continue;
            string name = str(method);
            auto reply = [&](const string& body) { std::cout << "{\"jsonrpc\": \"2.0\", \"id\": " << toJson(id) << ", " << body << "}" << std::endl; };
            auto result = [&](const string& fields) { reply("\"result\": {\"resultType\": \"complete\"" + (fields.empty() ? "" : ", " + fields) + "}"); };
            const string info = "\"serverInfo\": {\"name\": \"arab\", \"version\": \"2.4.0\"}";
            if (name == "initialize") result("\"protocolVersion\": \"2025-11-25\", \"capabilities\": {\"tools\": {}}, " + info);
            else if (name == "server/discover") result("\"supportedVersions\": " + versions + ", \"capabilities\": {\"tools\": {}}, " + info);
            else if (name == "ping") result("");
            else if (name == "tools/list") result("\"tools\": [" + tools + "], \"ttlMs\": 600000, \"cacheScope\": \"public\"");
            else if (name == "tools/call") {
                Value tn = field(params, "name"), a = field(params, "arguments"); string t = tn.is(K::Str) ? str(tn) : "";
                auto arg = [&](const char* k) { return str(field(a, k)); };
                auto answer = [&](const string& text, bool error) { result("\"content\": [{\"type\": \"text\", \"text\": " + q(valid(text)) + "}], \"isError\": " + (error ? "true" : "false")); };
                try {
                    fs::path tmp = fs::temp_directory_path() / U("arab-mcp-" + randomHex(8));
                    struct Clean { fs::path p; ~Clean() { std::error_code e; fs::remove_all(p, e); } } clean{tmp};
                    if (t == "arab_check" || t == "arab_run") {
                        fs::create_directories(tmp); writeFile(U8(tmp / U("code.arab")), arg("code"), false);
                        auto r = t == "arab_check" ? runSelf({"افحص", U8(tmp / U("code.arab"))}) : runSelf({"--معزول", "--مهلة=10", "شغل", U8(tmp / U("code.arab"))});
                        answer(r.second + (r.first && t == "arab_run" ? "\n[انتهى بخطأ؛ استعمل arab_check للتفاصيل]" : ""), r.first != 0);
                    } else if (t == "arab_build_project") {
                        string folder = arg("folder");
                        if (folder.empty() || folder[0] == '.' || folder[0] == '-' || folder.find_first_of("/\\:") != string::npos) fail("اسم المجلد يجب أن يكون اسماً بسيطاً داخل المجلد الحالي");
                        fs::create_directories(tmp); writeFile(U8(tmp / U("spec.نية")), arg("spec"), false);
                        auto r = runSelf({"نية", U8(tmp / U("spec.نية")), folder}); answer(r.second.empty() ? "فشل البناء: راجع صيغة الوصف" : r.second, r.first != 0);
                    } else if (t == "arab_reference")
                        answer("ARAB syntax: دالة name(a, b = 1):  صنف A يرث B ينفذ C:  اجعل x: عدد = 1  إذا/وإلا إذا/وإلا  طالما  لكل x في list:  حاول/التقط e/أخيرا  ارم  طابق v: حالة pattern:  م\"text {x}\"  استورد الملفات/جيسون/الشبكات/قواعد_البيانات/جسر/أمان. Blocks use indentation; اطبع prints.\n"
                               "Intent spec:\nمشروع name\nأدوار: مدير، موظف   (optional login)\n\nكيان product:\n    title: نص، مطلوب، فريد\n    price: مبلغ، أدنى 0\n    يقرأ: مدير، موظف\n    يكتب: مدير\n    شرط: price >= 0\nTypes: نص عدد_صحيح عدد مبلغ منطقي تاريخ مرجع <entity>.", false);
                    else reply("\"error\": {\"code\": -32602, \"message\": \"Unknown tool\"}");
                } catch (ArabError& e) { answer(e.msg, true); }
            } else reply("\"error\": {\"code\": -32601, \"message\": \"Method not found\"}");
        } catch (ArabError& e) { std::cout << "{\"jsonrpc\": \"2.0\", \"id\": null, \"error\": {\"code\": -32700, \"message\": \"Parse error\"}}" << std::endl; }
    }
    return 0;
}
}
