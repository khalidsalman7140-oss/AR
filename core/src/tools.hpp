// ARAB 2 — أدوات المشروع: مدير الحزم والمنسق
#pragma once
#include "parallel.hpp"

namespace arab {
// ---- مدير الحزم: مصادر محلية، تثبيت معزول داخل حزم/، وقفل ببصمات ----
inline bool safeName(const string& n) { return !n.empty() && n != "." && n != ".." && n.find_first_of("/\\") == string::npos; }
inline std::vector<std::pair<string, fs::path>> packageFiles(const fs::path& dir) {
    std::vector<std::pair<string, fs::path>> r;
    for (auto it = fs::recursive_directory_iterator(dir); it != fs::recursive_directory_iterator(); ++it) {
        string n = U8(it->path().filename());
        if (n == "حزم" || n == "حزمة.قفل" || n[0] == '.') { if (it->is_directory()) it.disable_recursion_pending(); continue; }
        if (it->is_symlink()) fail("الحزم لا تقبل الروابط الرمزية: " + n);
        if (it->is_regular_file()) r.push_back({fs::relative(it->path(), dir).generic_u8string(), it->path()});
    }
    std::sort(r.begin(), r.end()); return r;
}
inline string packageHash(const fs::path& dir) {
    string all; for (auto& f : packageFiles(dir)) { string c = readFile(U8(f.second)); all += f.first + '\0' + std::to_string(c.size()) + '\0' + c; }
    return sha256(all);
}
inline Dict* jsonFile(const fs::path& p) { Value v = fromJson(readFile(U8(p))); if (!v.is(K::Dict)) fail("ملف غير صالح: " + U8(p)); return static_cast<Dict*>(v.o); }
inline Dict* section(Dict* d, const string& k) { auto v = d->find(S(k)); if (!v) { Value n = Value::O(make<Dict>()); d->set(S(k), n); return static_cast<Dict*>(n.o); } if (!v->is(K::Dict)) fail("قسم غير صالح: " + k); return static_cast<Dict*>(v->o); }
// سجل الحزم: ملفات ثابتة <السجل>/<الاسم>/<الإصدار>.json يخدمها أي خادم ويب
inline bool isVersion(const string& v) { return !v.empty() && isdigit((unsigned char)v[0]) && v.find_first_not_of("0123456789.") == string::npos && v.back() != '.'; }
inline bool safePath(const string& p) { if (p.empty() || p[0] == '/' || p.find_first_of("\\:") != string::npos) return false; std::stringstream s(p); string part; while (std::getline(s, part, '/')) if (part.empty() || part == "." || part == "..") return false; return true; }
inline fs::path fetchPackage(const fs::path& root, string registry, const string& name, const string& version) {
    while (!registry.empty() && registry.back() == '/') registry.pop_back();
    bool local = registry.rfind("http://127.0.0.1", 0) == 0 || registry.rfind("http://localhost", 0) == 0;
    if (registry.rfind("https://", 0) != 0 && !local) fail("السجل يجب أن يكون https:// (أو محلياً)");
    Value v = fromJson(str(httpGet(registry + "/" + name + "/" + version + ".json")));
    if (!v.is(K::Dict)) fail("حزمة غير صالحة في السجل: " + name);
    auto files = static_cast<Dict*>(v.o)->find(S("ملفات")); if (!files || !files->is(K::Dict)) fail("حزمة بلا ملفات: " + name);
    fs::path dir = root / U(".arab_cache") / U(name + "-" + version); fs::remove_all(dir); fs::create_directories(dir);
    for (auto& e : static_cast<Dict*>(files->o)->items) if (e.live) { string rel = str(e.k); if (!safePath(rel)) fail("مسار خطر داخل الحزمة: " + rel); fs::create_directories((dir / U(rel)).parent_path()); writeFile(U8(dir / U(rel)), str(e.v), false); }
    return dir;
}
inline string registryOf(const fs::path& root) { auto v = jsonFile(root / U("حزمة.json"))->find(S("سجل")); if (!v) fail("أضف \"سجل\": \"https://...\" إلى حزمة.json"); return str(*v); }
inline void resolve(const fs::path& manifestDir, std::map<string, fs::path>& out, const fs::path& root) {
    Dict* deps = section(jsonFile(manifestDir / U("حزمة.json")), "تبعيات");
    for (auto& e : deps->items) if (e.live) {
        string name = str(e.k); if (!safeName(name)) fail("اسم حزمة غير صالح: " + name);
        fs::path src = isVersion(str(e.v)) ? fetchPackage(root, registryOf(root), name, str(e.v)) : U(str(e.v)); if (src.is_relative()) src = manifestDir / src;
        if (!fs::is_directory(src)) fail("مصدر الحزمة غير موجود: " + U8(src));
        src = fs::canonical(src);
        if (out.count(name)) { if (out[name] != src) fail("تعارض: الحزمة " + name + " مطلوبة من مصدرين"); continue; }
        out[name] = src;
        if (fs::exists(src / U("حزمة.json"))) resolve(src, out, root);
    }
}
// ---- المكتبات الخارجية: بيئة معزولة لكل مشروع بإصدارات مقفلة ----
inline bool safeSpec(const string& s) {  // يمنع تمرير خيارات أو أوامر إلى pip و npm
    if (s.empty() || s.size() > 100 || s[0] == '-' || s[0] == '.') return false;
    for (char c : s) if (!isalnum((unsigned char)c) && !strchr("._-[]@/+", c)) return false;
    return s.find("..") == string::npos;
}
inline void runTool(const std::vector<string>& cmd, const fs::path& cwd, const fs::path& log) {
    fs::create_directories(log.parent_path()); std::error_code ec; fs::remove(log, ec);
    os::Process p; if (!p.start(cmd, U8(cwd), U8(log))) fail("تعذر تشغيل " + cmd[0] + " (هل هو مثبت؟)");
    for (int i = 0; p.alive(); ++i) { if (i > 6000) { p.stop(); fail("طال التثبيت أكثر من 10 دقائق"); } std::this_thread::sleep_for(std::chrono::milliseconds(100)); }
    if (p.exitCode()) { string l = fs::exists(log) ? readFile(U8(log)) : ""; if (l.size() > 2000) l = l.substr(l.size() - 2000); fail("فشل: " + cmd[0] + "\n" + l); }
}
inline void installExternal(const fs::path& root, bool update) {
    Dict* manifest = jsonFile(root / U("حزمة.json")); if (!manifest->find(S("خارجية"))) return;
    Dict* ext = section(manifest, "خارجية"); fs::path lockPath = root / U("حزمة.خارجية.قفل"), env = root / U(".arab");
    Dict* lock = !update && fs::exists(lockPath) ? jsonFile(lockPath) : make<Dict>(); Dict* next = make<Dict>();
    for (auto& e : ext->items) if (e.live) {
        string language = str(e.k); if (language != "python" && language != "js") fail("المكتبات الخارجية: python أو js فقط");
        Dict* wanted = section(ext, language); if (!wanted->size()) continue;
        std::vector<std::pair<string, string>> specs; for (auto& w : wanted->items) if (w.live) { string n = str(w.k), v = str(w.v); if (!safeSpec(n) || (!v.empty() && !safeSpec(v))) fail("اسم مكتبة غير صالح: " + n); specs.push_back({n, v}); }
        std::vector<string> pinned; if (auto v = lock->find(S(language))) for (auto& x : list(*v)->v) { string s = str(x); if (safeSpec(s.substr(0, s.find("==")))) pinned.push_back(s); }
        // القفل صالح ما دام يغطي كل ما في البيان
        for (auto& s : specs) { string base = s.first.substr(0, s.first.find('[')); bool found = false; for (auto& p : pinned) { string name = p.substr(0, language == "python" ? p.find("==") : p.rfind('@')); std::replace(name.begin(), name.end(), '_', '-'); string b = base; std::replace(b.begin(), b.end(), '_', '-'); for (auto& c : name) c = tolower((unsigned char)c); for (auto& c : b) c = tolower((unsigned char)c); if (name == b && (s.second.empty() || p.find(s.second) != string::npos)) found = true; } if (!found) { pinned.clear(); break; } }
        std::vector<Value> result;
        if (language == "python") {
            string system = os::env("ARAB_PYTHON");
#ifdef _WIN32
            if (system.empty()) system = "python"; fs::path py = env / U("python/Scripts/python.exe");
#else
            if (system.empty()) system = "python3"; fs::path py = env / U("python/bin/python");
#endif
            if (!fs::exists(py)) runTool({system, "-m", "venv", U8(env / U("python"))}, root, env / U("install.log"));
            std::vector<string> cmd{U8(py), "-m", "pip", "install", "--disable-pip-version-check", "-q"};
            if (pinned.empty()) for (auto& s : specs) cmd.push_back(s.second.empty() ? s.first : s.first + "==" + s.second); else cmd.insert(cmd.end(), pinned.begin(), pinned.end());
            runTool(cmd, root, env / U("install.log"));
            runTool({U8(py), "-m", "pip", "freeze", "--disable-pip-version-check"}, root, env / U("freeze.txt"));
            std::istringstream lines(readFile(U8(env / U("freeze.txt")))); string l; while (std::getline(lines, l)) { if (!l.empty() && l.back() == '\r') l.pop_back(); if (l.find("==") != string::npos) result.push_back(S(l)); }
        } else {
            fs::path dir = env / U("node"); fs::create_directories(dir);
            if (!fs::exists(dir / U("package.json"))) writeFile(U8(dir / U("package.json")), "{\"private\": true}", false);
#ifdef _WIN32
            std::vector<string> cmd{"cmd", "/c", "npm"};
#else
            std::vector<string> cmd{"npm"};
#endif
            for (auto x : {"install", "--no-audit", "--no-fund", "--ignore-scripts", "--save-exact"}) cmd.push_back(x);
            if (pinned.empty()) for (auto& s : specs) cmd.push_back(s.second.empty() ? s.first : s.first + "@" + s.second); else cmd.insert(cmd.end(), pinned.begin(), pinned.end());
            runTool(cmd, dir, env / U("install.log"));
            Dict* deps = section(jsonFile(dir / U("package.json")), "dependencies"); for (auto& d : deps->items) if (d.live) result.push_back(S(str(d.k) + "@" + str(d.v)));
        }
        next->set(S(language), newList(result));
        std::cout << "ثُبتت مكتبات " << language << ": " << result.size() << std::endl;
    }
    writeFile(U8(lockPath), toJson(Value::O(next)) + "\n", false);
}
inline int packages(const std::vector<string>& a) {
    fs::path root = fs::current_path(), manifest = root / U("حزمة.json"), lock = root / U("حزمة.قفل");
    string cmd = a.empty() ? "" : a[0];
    if (cmd == "انشئ" && a.size() == 2) {
        if (fs::exists(manifest)) fail("المشروع منشأ مسبقاً");
        writeFile(U8(manifest), "{\"اسم\": " + toJson(S(a[1])) + ", \"إصدار\": \"0.1.0\", \"تبعيات\": {}}\n", false); return 0;
    }
    if (cmd == "انشر" && a.size() == 2) {  // ينشر الحزمة الحالية إلى مجلد سجل؛ الإصدار المنشور لا يتغير
        Dict* m = jsonFile(manifest); auto n = m->find(S("اسم")), v = m->find(S("إصدار"));
        if (!n || !v || !safeName(str(*n)) || !isVersion(str(*v))) fail("حزمة.json يحتاج \"اسم\" و\"إصدار\" رقمياً");
        fs::path target = U(a[1]) / U(str(*n)) / U(str(*v) + ".json"); if (fs::exists(target)) fail("هذا الإصدار منشور مسبقاً");
        auto files = make<Dict>(); for (auto& f : packageFiles(root)) if (f.first.rfind(".", 0) != 0) files->set(S(f.first), S(readFile(U8(f.second))));
        m->set(S("ملفات"), Value::O(files)); fs::create_directories(target.parent_path()); writeFile(U8(target), toJson(Value::O(m)) + "\n", false);
        std::cout << "نُشرت " << str(*n) << " " << str(*v) << std::endl; return 0;
    }
    if (cmd == "أضف" && a.size() == 2 && a[1].find('@') != string::npos) {
        string name = a[1].substr(0, a[1].find('@')), version = a[1].substr(a[1].find('@') + 1);
        if (!safeName(name) || !isVersion(version)) fail("الصيغة: اسم@1.0.0");
        Dict* m = jsonFile(manifest); section(m, "تبعيات")->set(S(name), S(version)); writeFile(U8(manifest), toJson(Value::O(m)) + "\n", false); return packages({"ثبت"});
    }
    if (cmd == "أضف" && a.size() == 2) {
        fs::path src = U(a[1]); if (!fs::is_regular_file(src / U("حزمة.json"))) fail("المصدر ليس حزمة (لا يحتوي حزمة.json)");
        auto name = str(*jsonFile(src / U("حزمة.json"))->find(S("اسم"))); if (!safeName(name)) fail("اسم حزمة غير صالح");
        Dict* m = jsonFile(manifest); section(m, "تبعيات")->set(S(name), S(a[1]));
        writeFile(U8(manifest), toJson(Value::O(m)) + "\n", false); return packages({"ثبت"});
    }
    if (cmd == "خارجي" && a.size() == 3) {  // arab حزم خارجي python openpyxl@3.1.5
        string language = a[1], spec = a[2], version; auto at = spec.rfind('@'); if (at != string::npos && at > 0) { version = spec.substr(at + 1); spec = spec.substr(0, at); }
        if ((language != "python" && language != "js") || !safeSpec(spec) || (!version.empty() && !safeSpec(version))) fail("الصيغة: arab حزم خارجي python|js اسم[@إصدار]");
        if (!fs::exists(manifest)) packages({"انشئ", "مشروع"});
        Dict* m = jsonFile(manifest); section(section(m, "خارجية"), language)->set(S(spec), S(version)); writeFile(U8(manifest), toJson(Value::O(m)) + "\n", false);
        installExternal(root, false); return 0;
    }
    if (cmd == "ثبت" || cmd == "حدث") {
        installExternal(root, cmd == "حدث");
        std::map<string, fs::path> deps; resolve(root, deps, root);
        Dict* old = fs::exists(lock) ? jsonFile(lock) : make<Dict>(); Dict* next = make<Dict>();
        for (auto& d : deps) {
            string h = packageHash(d.second);
            if (auto v = old->find(S(d.first)); v && cmd == "ثبت" && str(*v) != h) fail("محتوى الحزمة " + d.first + " تغير عن القفل؛ راجعه ثم نفذ: arab حزم حدث");
            next->set(S(d.first), S(h));
        }
        fs::remove_all(root / U("حزم"));
        for (auto& d : deps) for (auto& f : packageFiles(d.second)) { auto to = root / U("حزم") / U(d.first) / U(f.first); fs::create_directories(to.parent_path()); fs::copy_file(f.second, to); }
        writeFile(U8(lock), toJson(Value::O(next)) + "\n", false);
        std::cout << "ثُبتت " << deps.size() << " حزمة" << std::endl; return 0;
    }
    if (cmd == "تحقق") {
        Dict* l = jsonFile(lock); int bad = 0;
        for (auto& e : l->items) if (e.live) { fs::path p = root / U("حزم") / U(str(e.k)); if (!safeName(str(e.k)) || !fs::is_directory(p) || packageHash(p) != str(e.v)) { std::cout << "معدلة أو مفقودة: " << str(e.k) << std::endl; ++bad; } }
        if (!bad) std::cout << "كل الحزم مطابقة للقفل" << std::endl; return bad != 0;
    }
    std::cerr << "arab حزم انشئ <اسم> | أضف <مجلد أو اسم@إصدار> | خارجي python|js <مكتبة> | ثبت | حدث | تحقق | انشر <مجلد_السجل>" << std::endl; return 2;
}
// ---- المنسق: يوحد الإزاحة ويزيل الفراغات الزائدة دون تغيير أي رمز ----
inline string format(const string& src) {
    auto toks = lex(src);
    std::map<int, int> levelOf; int level = 0, last = 0;
    for (auto& t : toks) {
        if (t.t == Tk::Indent) ++level; else if (t.t == Tk::Dedent) --level;
        else if (t.t != Tk::Newline && t.t != Tk::End && t.line != last) { last = t.line; levelOf[t.line] = level; }
    }
    std::vector<string> lines; { std::stringstream s(src); string l; while (std::getline(s, l)) lines.push_back(l); }
    string out; int depth = 0, blank = 0, cur = 0;
    for (size_t i = 0; i < lines.size(); ++i) {
        string l = lines[i]; while (!l.empty() && std::strchr(" \t\r", l.back())) l.pop_back();
        size_t first = l.find_first_not_of(" \t"); string body = first == string::npos ? "" : l.substr(first);
        if (body.empty()) { if (++blank > 1 || out.empty()) continue; out += "\n"; continue; }
        blank = 0;
        if (depth > 0) out += l + "\n";  // داخل الأقواس: تُترك محاذاة الكاتب
        else {
            if (levelOf.count((int)i + 1)) cur = levelOf[(int)i + 1];
            else { for (size_t j = i + 1; j < lines.size(); ++j) if (levelOf.count((int)j + 1)) { cur = levelOf[(int)j + 1]; break; } }  // تعليق
            out += string(cur * 4, ' ') + body + "\n";
        }
        char q = 0; for (size_t k = 0; k < body.size(); ++k) { char c = body[k]; if (q) { if (c == '\\') ++k; else if (c == q) q = 0; } else if (c == '"' || c == '\'') q = c; else if (c == '#') break; else if (std::strchr("([{", c)) ++depth; else if (std::strchr(")]}", c)) --depth; }
    }
    while (out.size() > 1 && out.back() == '\n' && out[out.size() - 2] == '\n') out.pop_back();
    auto after = lex(out);  // ضمان: الرموز لم تتغير
    if (after.size() != toks.size()) fail("تعذر التنسيق بأمان");
    for (size_t i = 0; i < after.size(); ++i) if (after[i].t != toks[i].t || after[i].s != toks[i].s) fail("تعذر التنسيق بأمان");
    return out;
}
}
