// ARAB 2 — فاحص الأنواع الساكن (تدريجي): لا يبلّغ إلا عما هو خطأ مؤكد إن نُفذ
#pragma once
#include <map>
#include <set>
#include "parser.hpp"

namespace arab {
struct Diag { int line; string msg; };
class TypeChecker {
    struct Fn { std::vector<string> names, types, tvars; int required = 0; string ret; bool async = false; };
    struct Cls { string parent; std::map<string, Fn> methods; std::vector<string> faces, tvars; bool isInterface = false; };
    std::map<string, Fn> fns; std::map<string, Cls> classes; std::map<string, int> bindings;
    std::set<string> attrs;  // كل سمة تُسند في أي مكان
    using Env = std::map<string, string>;
    static string head(const string& t) { string x = base(t); auto p = x.find('['); return p == string::npos ? x : x.substr(0, p); }
    static std::vector<string> typeArgs(const string& t) {
        string x = base(t); std::vector<string> r; auto p = x.find('['); if (p == string::npos) return r;
        int level = 0; string cur;
        for (size_t i = p + 1; i + 1 < x.size(); ++i) { char c = x[i]; if (c == '[') ++level; if (c == ']') --level; if (c == ',' && !level) { r.push_back(cur); cur.clear(); } else cur += c; }
        r.push_back(cur); return r;
    }
    using Binds = std::map<string, string>;
    static string subst(const string& t, const Binds& b) {
        string out, w; auto flush = [&] { if (!w.empty()) { auto i = b.find(w); out += i == b.end() ? w : i->second; w.clear(); } };
        for (char c : t) if (c == '[' || c == ']' || c == ',' || c == '?') { flush(); out += c; } else w += c;
        flush();
        return out.find("[]") != string::npos || out.find("[,") != string::npos || out.find(",]") != string::npos ? head(out) : out;
    }
    // يربط متغيرات النوع من نوع الوسيط الفعلي
    void unify(const string& param, const string& got, const std::vector<string>& vars, Binds& b) {
        if (got.empty()) return;
        string h = head(param);
        if (std::find(vars.begin(), vars.end(), h) != vars.end()) { if (!b.count(h)) b[h] = got; return; }
        auto x = typeArgs(param), y = typeArgs(got);
        if (x.size() == y.size() && h == head(got)) for (size_t i = 0; i < x.size(); ++i) unify(x[i], y[i], vars, b);
    }
    bool subclassOrImpl(const string& c, const string& of) {
        string x = c;
        for (int i = 0; i < 100 && classes.count(x); ++i) { if (x == of) return true; for (auto& f : classes[x].faces) if (f == of) return true; x = classes[x].parent; }
        return x == of;
    }
    static string base(const string& t) { return !t.empty() && t.back() == '?' ? t.substr(0, t.size() - 1) : t; }
    bool numeric(const string& t) { return t == "عدد" || t == "عدد_صحيح" || t == "عدد_عشري"; }
    // true ما لم يكن التعارض مؤكداً
    bool fits(const string& got, const string& want) {
        if (got.empty() || want.empty()) return true;
        string w = head(want), g = head(got);
        if (w == "أي") return true;
        if (got == "فارغ") return want.back() == '?' || w == "فارغ";
        if (got.back() == '?') return true;
        if (w == g) {
            auto x = typeArgs(got), y = typeArgs(want); if (x.size() != y.size() || (w != "قائمة" && w != "قاموس" && !classes.count(w))) return true;
            for (size_t i = 0; i < x.size(); ++i) if (x[i] != y[i] && !x[i].empty() && y[i] != "أي" && x[i] != "أي" && !(y[i] == "عدد" && numeric(x[i])) && !(x[i] == "عدد" && numeric(y[i]))) return false;
            return true;
        }
        if (w == "عدد") return numeric(g);
        if (g == "عدد") return w == "عدد_صحيح" || w == "عدد_عشري";
        if (classes.count(g)) return w == "كائن" || subclassOrImpl(g, w);
        if (w == "كائن" || classes.count(w)) return g == "كائن";
        return false;
    }
    void expect(const string& got, const string& want, int line, const string& what) {
        if (!fits(got, want)) errors.push_back({line, what + ": المتوقع " + want + " والمعطى " + got});
    }
    static Fn signature(Node* f) {
        Fn s; s.names = f->params; s.types = f->ptypes; s.ret = f->type; s.tvars = f->tvars; s.async = f->isAsync;
        for (size_t i = 0; i < f->params.size(); ++i) if (!f->defaults[i]) s.required = (int)i + 1;
        return s;
    }
    void collect(Node* n) {
        if (!n) return;
        if (n->n == N::Func || n->n == N::Class || n->n == N::Interface) ++bindings[n->s];
        if (n->n == N::Case) { std::vector<string> c; captures(*n->pat, c); for (auto& x : c) ++bindings[x]; }
        if (n->n == N::Assign && n->kids[0]->n == N::Name) ++bindings[n->kids[0]->s];
        if (n->n == N::Assign && n->kids[0]->n == N::Attr) attrs.insert(n->kids[0]->s);
        if (n->n == N::For || (n->n == N::Try && n->other)) ++bindings[n->s];
        if (n->n == N::Import) ++bindings[!n->alias.empty() ? n->alias : !n->item.empty() ? n->item : n->s];
        for (auto& x : n->params) if (n->n == N::Func || n->n == N::Lambda) ++bindings[x];
        for (auto& k : n->kids) collect(k.get()); collect(n->body.get()); collect(n->other.get()); collect(n->fin.get());
    }
    const Fn* method(string c, const string& m) {
        for (int i = 0; i < 100 && classes.count(c); ++i) { auto it = classes[c].methods.find(m); if (it != classes[c].methods.end()) return &it->second; c = classes[c].parent; }
        return nullptr;
    }
    // هل سلسلة الوراثة كلها معروفة؟
    bool closed(string c) { for (int i = 0; i < 100; ++i) { if (!classes.count(c)) return false; if (classes[c].parent.empty()) return true; c = classes[c].parent; } return false; }
    string call(const Fn& f, size_t skip, const std::vector<string>& args, const std::vector<string>& named, int line, const string& name, Binds b = {}, const std::vector<string>& extra = {}) {
        size_t positional = args.size() - named.size();
        std::vector<int> slot(f.names.size(), -1);
        if (positional + skip > f.names.size()) { errors.push_back({line, "الدالة \"" + name + "\" لا تقبل " + std::to_string(args.size()) + " وسائط"}); return ""; }
        for (size_t i = 0; i < positional; ++i) slot[i + skip] = (int)i;
        for (size_t k = 0; k < named.size(); ++k) {
            size_t i = skip; while (i < f.names.size() && f.names[i] != named[k]) ++i;
            if (i == f.names.size()) { errors.push_back({line, "الدالة \"" + name + "\" ليس فيها معامل \"" + named[k] + "\""}); return ""; }
            if (slot[i] >= 0) { errors.push_back({line, "الوسيط \"" + named[k] + "\" مُرر مرتين"}); return ""; }
            slot[i] = (int)(positional + k);
        }
        for (size_t i = skip; i < (size_t)f.required; ++i) if (slot[i] < 0) { errors.push_back({line, "الوسيط \"" + f.names[i] + "\" مفقود في " + name}); return ""; }
        std::vector<string> vars = f.tvars; vars.insert(vars.end(), extra.begin(), extra.end());
        for (size_t i = skip; i < f.names.size(); ++i) if (slot[i] >= 0) unify(f.types[i], args[slot[i]], vars, b);
        Binds full = b; for (auto& v : vars) if (!full.count(v)) full[v] = "";
        for (size_t i = skip; i < f.names.size(); ++i) if (slot[i] >= 0) expect(args[slot[i]], subst(f.types[i], full), line, "الوسيط \"" + f.names[i] + "\" في " + name);
        string r = subst(f.ret, full); return f.async ? "وعد[" + r + "]" : r;
    }
    string expr(Node* e, Env& env) {
        int l = e->line;
        switch (e->n) {
        case N::Int: return "عدد_صحيح"; case N::Float: return "عدد_عشري"; case N::Str: return "نص"; case N::Bool: return "منطقي"; case N::Nil: return "فارغ";
        case N::List: { string common; bool same = !e->kids.empty();
            for (size_t i = 0; i < e->kids.size(); ++i) { string t = expr(e->kids[i].get(), env); if (!i) common = t; else if (t != common) same = false; }
            return same && !common.empty() ? "قائمة[" + common + "]" : "قائمة"; }
        case N::Interp: for (auto& k : e->kids) expr(k.get(), env); return "نص";
        case N::Await: { auto a = typeArgs(expr(e->kids[0].get(), env)); return a.size() == 1 ? a[0] : ""; }
        case N::Dict: for (auto& k : e->kids) expr(k.get(), env); return "قاموس";
        case N::Name: return env.count(e->s) ? env[e->s] : "";
        case N::Lambda: { Env inner = env; for (size_t i = 0; i < e->params.size(); ++i) inner[e->params[i]] = e->ptypes[i]; block(e->body.get(), inner, ""); return "دالة"; }
        case N::Unary: { string t = base(expr(e->kids[0].get(), env)); if (e->s == "ليس") return "منطقي"; if (t == "نص" || t == "قائمة" || t == "قاموس") errors.push_back({l, "لا يمكن عكس إشارة " + t}); return t; }
        case N::Logic: { string a = expr(e->kids[0].get(), env), b = expr(e->kids[1].get(), env); return a == b ? a : ""; }
        case N::Binary: {
            string a = expr(e->kids[0].get(), env), b = expr(e->kids[1].get(), env), op = e->s;
            for (auto* t : {&a, &b}) if (head(*t) == "قائمة" || head(*t) == "قاموس") *t = head(*t) + (t->back() == '?' ? "?" : "");  // العمليات لا تتأثر بنوع العناصر
            if (op == "==" || op == "!=" || op == "في" || op == "ليس في") return "منطقي";
            bool compare = op == "<" || op == ">" || op == "<=" || op == ">=";
            if (a.empty() || b.empty() || a.back() == '?' || b.back() == '?') return compare ? "منطقي" : "";
            auto num = [&](const string& t) { return numeric(t) || t == "منطقي"; };
            bool money = a == "مبلغ" || b == "مبلغ"; auto whole = [](const string& t) { return t == "مبلغ" || t == "عدد_صحيح" || t == "منطقي" || t == "عدد"; };
            string r; bool ok = false;
            if (num(a) && num(b)) { ok = true; r = op == "/" || a == "عدد_عشري" || b == "عدد_عشري" ? "عدد_عشري" : a == "عدد" || b == "عدد" || op == "أس" ? "عدد" : "عدد_صحيح"; }
            else if (money && whole(a) && whole(b)) { ok = compare || op == "+" || op == "-" || op == "*" || op == "/"; r = "مبلغ"; }
            else if (a == "نص" && b == "نص") { ok = compare || op == "+"; r = "نص"; }
            else if (a == "قائمة" && b == "قائمة") { ok = op == "+"; r = "قائمة"; }
            else if ((a == "نص" || a == "قائمة") && (b == "عدد_صحيح" || b == "عدد")) { ok = op == "*"; r = a; }
            if (!ok) errors.push_back({l, "عملية \"" + op + "\" غير صالحة بين " + a + " و " + b});
            return compare ? "منطقي" : r;
        }
        case N::Attr: { string t = expr(e->kids[0].get(), env);
            if (closed(head(t)) && !attrs.count(e->s) && !method(head(t), e->s)) errors.push_back({l, "الصنف " + t + " ليس فيه سمة \"" + e->s + "\""});
            return ""; }
        case N::Index: { string o = expr(e->kids[0].get(), env); expr(e->kids[1].get(), env);
            auto a = typeArgs(o); if (head(o) == "قائمة" && a.size() == 1) return a[0]; if (head(o) == "قاموس" && a.size() == 2) return a[1]; return ""; }
        case N::Call: {
            Node* f = e->kids[0].get(); std::vector<string> args; string recv;
            if (f->n == N::Attr) recv = expr(f->kids[0].get(), env); else if (f->n != N::Name) expr(f, env);
            for (size_t i = 1; i < e->kids.size(); ++i) args.push_back(expr(e->kids[i].get(), env));
            if (f->n == N::Name && !env.count(f->s)) {
                if (fns.count(f->s)) return call(fns[f->s], 0, args, e->params, l, f->s);
                if (classes.count(f->s)) {
                    Cls& c = classes[f->s];
                    if (c.isInterface) { errors.push_back({l, "لا يمكن إنشاء كائن من واجهة " + f->s}); return ""; }
                    Binds b;
                    if (const Fn* init = method(f->s, "بناء")) {
                        for (size_t i = 0; i + e->params.size() < args.size() && i + 1 < init->types.size(); ++i) unify(init->types[i + 1], args[i], c.tvars, b);
                        call(*init, 1, args, e->params, l, f->s, b, c.tvars);
                    } else if (closed(f->s) && !args.empty()) errors.push_back({l, "الصنف " + f->s + " لا يقبل معاملات"});
                    if (c.tvars.empty()) return f->s;
                    string r = f->s + "["; for (size_t i = 0; i < c.tvars.size(); ++i) { if (!b.count(c.tvars[i])) return f->s; r += (i ? "," : "") + b[c.tvars[i]]; } return r + "]";
                }
                if (!bindings.count(f->s)) {
                    if (f->s == "طول") return "عدد_صحيح"; if (f->s == "نص" || f->s == "نوع" || f->s == "اسأل") return "نص"; if (f->s == "مبلغ") return "مبلغ";
                    if (f->s == "عدد") return "عدد"; if (f->s == "مدى" || f->s == "فرز" || f->s == "قائمة") return "قائمة";
                }
            }
            if (f->n == N::Attr && closed(head(recv)) && !attrs.count(f->s)) {
                string cls = head(recv);
                if (const Fn* m = method(cls, f->s)) {
                    Binds b; auto a = typeArgs(recv); auto& tv = classes[cls].tvars; for (size_t i = 0; i < tv.size(); ++i) b[tv[i]] = i < a.size() ? a[i] : "";
                    return call(*m, 1, args, e->params, l, f->s, b);
                }
                errors.push_back({l, (classes[cls].isInterface ? "الواجهة " : "الصنف ") + cls + " ليس فيه دالة \"" + f->s + "\""});
            }
            return "";
        }
        default: return "";
        }
    }
    static void assigned(Node* n, std::set<string>& out) {
        if (!n || n->n == N::Func || n->n == N::Class) return;
        if (n->n == N::Case) { std::vector<string> c; captures(*n->pat, c); out.insert(c.begin(), c.end()); }
        if ((n->n == N::Assign || n->n == N::AugAssign) && n->kids[0]->n == N::Name) out.insert(n->kids[0]->s);
        if (n->n == N::For) out.insert(n->s);
        for (auto& k : n->kids) assigned(k.get(), out); assigned(n->body.get(), out); assigned(n->other.get(), out); assigned(n->fin.get(), out);
    }
    void function(Node* f, const Env& outer, const string& self) {
        std::vector<string> vars = f->tvars; if (!self.empty() && classes.count(self)) vars.insert(vars.end(), classes[self].tvars.begin(), classes[self].tvars.end());
        Binds erase; for (auto& v : vars) erase[v] = "";
        Env env = outer; std::set<string> local; assigned(f->body.get(), local); for (auto& n : local) env.erase(n);
        for (size_t i = 0; i < f->params.size(); ++i) {
            env[f->params[i]] = subst(f->ptypes[i], erase);
            if (f->defaults[i]) expect(expr(f->defaults[i].get(), env), f->ptypes[i], f->line, "القيمة الافتراضية لـ " + f->params[i]);
        }
        if (!self.empty() && !f->params.empty() && f->ptypes[0].empty()) env[f->params[0]] = self;
        block(f->body.get(), env, subst(f->type, erase));
    }
    void block(Node* b, Env& env, const string& ret) { if (b) for (auto& s : b->kids) stmt(s.get(), env, ret); }
    void stmt(Node* s, Env& env, const string& ret) {
        switch (s->n) {
        case N::Assign: {
            string v = expr(s->kids[1].get(), env); Node* t = s->kids[0].get();
            if (t->n != N::Name) { expr(t->kids[0].get(), env); break; }
            if (!s->type.empty()) env[t->s] = s->type;
            if (env.count("#" + t->s) || !s->type.empty()) { expect(v, env[t->s], s->line, "الإسناد إلى " + t->s); env["#" + t->s] = "1"; }
            else if (bindings[t->s] == 1) env[t->s] = v.rfind("قائمة", 0) == 0 ? "قائمة" : v;  // عناصر القائمة قد تتغير  // يُستدل النوع فقط لما يُسند مرة واحدة
        } break;
        case N::AugAssign: expr(s->kids[1].get(), env); break;
        case N::Return: { string t = s->kids.empty() ? "فارغ" : expr(s->kids[0].get(), env); expect(t, ret, s->line, "القيمة المرجعة"); } break;
        case N::Func: function(s, env, ""); break;
        case N::Class: {
            for (auto& m : s->body->kids) function(m.get(), env, s->s);
            for (auto& face : s->implements) {
                if (!classes.count(face)) continue;
                if (!classes[face].isInterface) { errors.push_back({s->line, face + " ليست واجهة"}); continue; }
                for (auto& r : classes[face].methods) {
                    const Fn* m = method(s->s, r.first);
                    if (!m) { if (closed(s->s)) errors.push_back({s->line, "الصنف " + s->s + " لا ينفذ \"" + r.first + "\" من الواجهة " + face}); continue; }
                    size_t n = r.second.names.size();
                    if (n < (size_t)m->required || n > m->names.size()) { errors.push_back({s->line, "توقيع \"" + r.first + "\" لا يطابق الواجهة " + face}); continue; }
                    for (size_t i = 1; i < n; ++i) expect(r.second.types[i], m->types[i], s->line, "معامل \"" + m->names[i] + "\" في " + r.first);
                    if (!r.second.ret.empty()) expect(m->ret, r.second.ret, s->line, "مرجع " + r.first);
                }
            }
        } break;
        case N::Interface: break;
        case N::Match: {
            expr(s->kids[0].get(), env);
            for (size_t i = 1; i < s->kids.size(); ++i) { Node* c = s->kids[i].get(); for (auto& g : c->kids) expr(g.get(), env); block(c->body.get(), env, ret); }
            block(s->other.get(), env, ret);
        } break;
        default: {
            for (auto& k : s->kids) expr(k.get(), env);
            block(s->body.get(), env, ret); block(s->other.get(), env, ret); block(s->fin.get(), env, ret);
        }
        }
    }
public:
    std::vector<Diag> errors;
    void check(Node* program) {
        collect(program);
        for (auto& s : program->kids) {
            if (s->n == N::Func && bindings[s->s] == 1) fns[s->s] = signature(s.get());
            if (s->n == N::Class && bindings[s->s] == 1) { Cls c; c.parent = s->item; c.faces = s->implements; c.tvars = s->tvars; for (auto& m : s->body->kids) c.methods[m->s] = signature(m.get()); classes[s->s] = c; }
            if (s->n == N::Interface && bindings[s->s] == 1) { Cls c; c.isInterface = true; for (auto& m : s->kids) c.methods[m->s] = signature(m.get()); classes[s->s] = c; }
        }
        Env env; block(program, env, "");
    }
};
}
