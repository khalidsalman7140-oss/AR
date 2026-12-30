// ARAB 2 — المنقح: بروتوكول Debug Adapter (يعمل مع VS Code)
#pragma once
#include <iostream>
#include <set>
#include <sstream>
#include "stdlib.hpp"

namespace arab {
struct Dap {
    std::ostream out; std::streambuf* original;
    int seq = 0; std::set<int> breakpoints; string program; bool stopOnEntry = false;
    enum Mode { Run, StepIn, Over, Out } mode = Run; std::vector<int> lines; size_t stepDepth = 0;
    std::vector<Value> refs;  // مراجع المتغيرات القابلة للفتح
    VM* vm = nullptr;
    explicit Dap(std::streambuf* b) : out(b), original(b) {}
    static Value get(const Value& v, const char* k) { if (!v.is(K::Dict)) return Value(); auto x = static_cast<Dict*>(v.o)->find(S(k)); return x ? *x : Value(); }
    static string text(const Value& v) { return v.is(K::Str) ? static_cast<Str*>(v.o)->s : ""; }
    static string q(const string& s) { return toJson(S(s)); }
    void send(const string& body) { out << "Content-Length: " << body.size() << "\r\n\r\n" << body << std::flush; }
    void event(const string& name, const string& body = "{}") { send("{\"seq\": " + std::to_string(++seq) + ", \"type\": \"event\", \"event\": " + q(name) + ", \"body\": " + body + "}"); }
    void respond(const Value& req, const string& body = "{}", bool ok = true) {
        send("{\"seq\": " + std::to_string(++seq) + ", \"type\": \"response\", \"request_seq\": " + toJson(get(req, "seq")) + ", \"success\": " + (ok ? "true" : "false") + ", \"command\": " + toJson(get(req, "command")) + ", \"body\": " + body + "}");
    }
    bool read(Value& msg) {
        string header; size_t len = 0;
        while (std::getline(std::cin, header) && header != "\r" && !header.empty()) if (header.rfind("Content-Length:", 0) == 0) len = std::strtoul(header.c_str() + 15, nullptr, 10);
        if (!std::cin || !len || len > (4u << 20)) return false;
        string body(len, 0); std::cin.read(&body[0], len); msg = fromJson(body); return true;
    }
    static bool sameFile(const string& a, const string& b) { std::error_code ec; return fs::equivalent(U(a), U(b), ec); }
    string describe(const Value& v) {
        string s = show(v, true); if (s.size() > 200) { size_t n = 200; while (n && (s[n] & 0xC0) == 0x80) --n; s = s.substr(0, n) + "…"; }
        int ref = 0; if (v.is(K::List) || v.is(K::Dict) || v.is(K::Instance)) { refs.push_back(v); vm->temps.push_back(v); ref = 1000 + (int)refs.size() - 1; }
        return "\"value\": " + q(s) + ", \"type\": " + q(typeName(v)) + ", \"variablesReference\": " + std::to_string(ref);
    }
    void variable(string& r, const string& name, const Value& v) { if (undefined(v)) return; r += (r.empty() ? "" : ", ") + ("{\"name\": " + q(name) + ", " + describe(v) + "}"); }
    string variables(int ref) {
        string r;
        if (ref >= 1000 && ref - 1000 < (int)refs.size()) {
            Value v = refs[ref - 1000];
            if (v.is(K::List)) { auto& l = static_cast<List*>(v.o)->v; for (size_t i = 0; i < l.size() && i < 500; ++i) variable(r, std::to_string(i), l[i]); }
            else { Dict* d = v.is(K::Dict) ? static_cast<Dict*>(v.o) : static_cast<Instance*>(v.o)->fields; int n = 0; for (auto& e : d->items) if (e.live && n++ < 500) variable(r, show(e.k), e.v); }
        } else if (ref == 1) {  // المحليات
            Frame& f = vm->frames.back(); Proto* p = f.fn->p;
            for (int i = 0; i < p->nlocals; ++i) variable(r, p->localNames[i], p->captures ? f.env->slots[i] : vm->stack[f.base + i]);
        } else if (ref == 2) { Module* m = vm->frames.back().fn->p->mod; for (size_t i = 0; i < m->vals.size(); ++i) variable(r, m->names[i], m->vals[i]); }
        return "{\"variables\": [" + r + "]}";
    }
    // يعالج الطلبات حتى يأمر المستخدم بالمتابعة
    void paused(const string& reason) {
        event("stopped", "{\"reason\": " + q(reason) + ", \"threadId\": 1, \"allThreadsStopped\": true}");
        Value m;
        while (read(m)) {
            string c = text(get(m, "command"));
            if (c == "continue") { mode = Run; respond(m, "{\"allThreadsContinued\": true}"); return; }
            if (c == "next") { mode = Over; stepDepth = vm->frames.size(); respond(m); return; }
            if (c == "stepIn") { mode = StepIn; respond(m); return; }
            if (c == "stepOut") { mode = Out; stepDepth = vm->frames.size(); respond(m); return; }
            handle(m);
        }
        std::_Exit(0);
    }
    void handle(const Value& m) {
        string c = text(get(m, "command")); Value a = get(m, "arguments");
        if (c == "setBreakpoints") {
            string path = text(get(get(a, "source"), "path")); string r; Value list_ = get(a, "breakpoints"); bool mine = sameFile(path, program);
            if (mine) breakpoints.clear();
            if (list_.is(K::List)) for (auto& b : list(list_)->v) { int line = (int)integer(get(b, "line")); if (mine) breakpoints.insert(line); r += (r.empty() ? "" : ", ") + ("{\"verified\": " + string(mine ? "true" : "false") + ", \"line\": " + std::to_string(line) + "}"); }
            respond(m, "{\"breakpoints\": [" + r + "]}");
        } else if (c == "threads") respond(m, "{\"threads\": [{\"id\": 1, \"name\": \"ARAB\"}]}");
        else if (c == "stackTrace" && vm) {
            string r; int n = 0;
            for (size_t i = vm->frames.size(); i--; ++n) { Frame& f = vm->frames[i]; Proto* p = f.fn->p; size_t at = n && f.ip ? f.ip - 1 : f.ip; int line = at < p->code.size() ? p->code[at].line : 1;
                r += (r.empty() ? "" : ", ") + ("{\"id\": " + std::to_string(i + 1) + ", \"name\": " + q(p->name) + ", \"line\": " + std::to_string(std::max(1, line)) + ", \"column\": 1, \"source\": {\"path\": " + q(p->file) + "}}"); }
            respond(m, "{\"stackFrames\": [" + r + "], \"totalFrames\": " + std::to_string(n) + "}");
        } else if (c == "scopes") respond(m, "{\"scopes\": [{\"name\": \"المحلية\", \"variablesReference\": 1, \"expensive\": false}, {\"name\": \"العامة\", \"variablesReference\": 2, \"expensive\": false}]}");
        else if (c == "variables" && vm) respond(m, variables((int)integer(get(a, "variablesReference"))));
        else if (c == "evaluate" && vm) {
            string name = text(get(a, "expression")); Frame& f = vm->frames.back(); Proto* p = f.fn->p; Value v = undefinedValue();
            for (int i = 0; i < p->nlocals; ++i) if (p->localNames[i] == name) v = p->captures ? f.env->slots[i] : vm->stack[f.base + i];
            if (undefined(v)) if (Value* g = p->mod->find(name)) v = *g;
            if (undefined(v)) respond(m, "{}", false); else { string d = describe(v); d.replace(d.find("\"value\""), 7, "\"result\""); respond(m, "{" + d + "}"); }
        } else if (c == "disconnect" || c == "terminate") { respond(m); std::_Exit(0); }
        else respond(m, "{}", c == "attach" ? false : true);
    }
    void step(VM& v, const Ins& in) {
        size_t depth = v.frames.size();
        if (in.line <= 0) return;
        lines.resize(depth, -1);  // آخر سطر في كل إطار: العودة من نداء لا تعيد التوقف
        if (lines[depth - 1] == in.line) return;
        lines[depth - 1] = in.line;
        vm = &v; Frame& f = v.frames.back(); --f.ip;  // لعرض السطر الحالي
        string reason;
        if (stopOnEntry) { reason = "entry"; stopOnEntry = false; }
        else if (mode == StepIn || (mode == Over && depth <= stepDepth) || (mode == Out && depth < stepDepth)) reason = "step";
        else if (breakpoints.count(in.line) && sameFile(f.fn->p->file, program)) reason = "breakpoint";
        if (!reason.empty()) { refs.clear(); paused(reason); }
        ++v.frames.back().ip;
    }
};
// يحوّل مخرجات البرنامج إلى أحداث output
struct DapOutput : std::stringbuf {
    Dap& d; explicit DapOutput(Dap& d) : d(d) {}
    int sync() override { if (!str().empty()) { d.event("output", "{\"category\": \"stdout\", \"output\": " + Dap::q(str()) + "}"); str(""); } return 0; }
};
}
