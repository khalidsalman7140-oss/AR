// ARAB 2 — المترجم: AST -> Bytecode مع فحوص ساكنة
#pragma once
#include <set>
#include "parser.hpp"
#include "runtime.hpp"

namespace arab {
struct Program { std::vector<std::unique_ptr<Proto>> protos; };

class Compiler {
    struct Scope {
        Scope* parent; Proto* p; std::unordered_map<string, int> locals;
        std::unordered_map<string, string> types; std::set<string> consts, outer;
        std::string returnType; bool method = false;
    };
    struct TryCtx { Node* fin; bool active; };
    struct Loop { std::vector<size_t> breaks, continues; size_t tries; bool isFor; };
    Program& prog; Module* mod; Scope* sc = nullptr; Proto* p = nullptr;
    std::vector<Loop> loops; std::vector<TryCtx> tries;
    std::unordered_map<string, string> gtypes; std::set<string> gconsts, gdefined, builtins;
    std::vector<std::pair<string, int>> refs; std::vector<string> typeVars;

    [[noreturn]] void error(const string& m, int l) { throw CompileError(m, l); }
    size_t emit(Op op, int line, int a = 0, int b = 0) { p->code.push_back({op, a, b, line}); return p->code.size() - 1; }
    void patch(size_t at) { p->code[at].a = (int)p->code.size(); }
    int constant(Value v) { p->consts.push_back(v); return (int)p->consts.size() - 1; }
    int str(const string& s) {
        for (size_t i = 0; i < p->consts.size(); ++i) if (p->consts[i].is(K::Str) && static_cast<Str*>(p->consts[i].o)->s == s) return (int)i;
        return constant(S(s));
    }
    // ---- الأسماء ----
    void collect(Node* n, std::vector<string>& names, std::set<string>& outer) {
        if (!n || n->n == N::Lambda) return;
        if (n->n == N::Func || n->n == N::Class || n->n == N::Interface) { names.push_back(n->s); return; }
        if (n->n == N::Case) captures(*n->pat, names);
        if (n->n == N::Nonlocal) for (auto& x : n->params) outer.insert(x);
        if (n->n == N::Assign && n->kids[0]->n == N::Name) names.push_back(n->kids[0]->s);
        if (n->n == N::For) names.push_back(n->s);
        if (n->n == N::Import) names.push_back(!n->alias.empty() ? n->alias : !n->item.empty() ? n->item : n->s);
        if (n->n == N::Try && n->other) names.push_back(n->s);
        for (auto& k : n->kids) collect(k.get(), names, outer);
        collect(n->body.get(), names, outer); collect(n->other.get(), names, outer); collect(n->fin.get(), names, outer);
    }
    static bool hasNested(Node* n) {
        if (!n) return false;
        if (n->n == N::Func || n->n == N::Lambda || n->n == N::Class) return true;
        for (auto& k : n->kids) if (hasNested(k.get())) return true;
        for (auto& k : n->defaults) if (hasNested(k.get())) return true;
        return hasNested(n->body.get()) || hasNested(n->other.get()) || hasNested(n->fin.get());
    }
    static bool hasYield(Node* n) {
        if (!n || n->n == N::Func || n->n == N::Lambda || n->n == N::Class) return false;
        if (n->n == N::Yield) return true;
        for (auto& k : n->kids) if (hasYield(k.get())) return true;
        return hasYield(n->body.get()) || hasYield(n->other.get()) || hasYield(n->fin.get());
    }
    bool isBuiltin(const string& n) {
        for (Scope* s = sc; s; s = s->parent) if (s->locals.count(n)) return false;
        return !gdefined.count(n) && builtins.count(n);
    }
    void access(const string& name, int line, bool store) {
        int hops = 0;
        for (Scope* s = sc; s; s = s->parent) {
            auto it = s->locals.find(name);
            if (it != s->locals.end()) {
                if (store && s->consts.count(name) && s != sc) error("لا يمكن تغيير الثابت: " + name, line);
                if (s == sc && !s->p->captures) emit(store ? Op::STORE_L : Op::LOAD_L, line, it->second);
                else emit(store ? Op::STORE_E : Op::LOAD_E, line, it->second, hops);
                return;
            }
            if (s->p->captures) ++hops;
        }
        if (!store && !gdefined.count(name) && builtins.count(name)) { emit(Op::LOAD_B, line, str(name)); return; }
        if (!store) refs.push_back({name, line});
        if (store && sc && gconsts.count(name)) error("لا يمكن تغيير الثابت: " + name, line);
        emit(store ? Op::STORE_G : Op::LOAD_G, line, mod->slot(name));
    }
    string declared(const string& name) {
        for (Scope* s = sc; s; s = s->parent) if (s->locals.count(name)) return s->types.count(name) ? s->types[name] : "";
        return gtypes.count(name) ? gtypes[name] : "";
    }
    static string literalType(Node* e) {
        return e->n == N::Int || e->n == N::Float ? "عدد" : e->n == N::Str ? "نص" : e->n == N::Bool ? "منطقي" : e->n == N::Nil ? "فارغ" : e->n == N::List ? "قائمة" : e->n == N::Dict ? "قاموس" : "";
    }
    void staticType(Node* e, const string& type, int line) {
        string lit = literalType(e); if (type.empty() || lit.empty()) return;
        string base = type.back() == '?' ? type.substr(0, type.size() - 1) : type;
        base = base.substr(0, base.find('['));
        bool ok = base == "أي" || lit == base || (lit == "فارغ" && type.back() == '?') || (base == "عدد_صحيح" && e->n == N::Int) || (base == "عدد_عشري" && e->n == N::Float);
        if (!ok) error("خطأ أنواع: المتوقع " + type + " والمعطى " + lit, line);
    }
    void store(const string& name, int line) {
        string ty = declared(name);
        if (!ty.empty()) emit(Op::CHECK, line, str(ty), str(name));
        access(name, line, true);
    }
    // ---- التعبيرات ----
    void expr(Node* e) {
        int l = e->line;
        switch (e->n) {
        case N::Int: {
            try { emit(Op::PUSHK, l, constant(Value::I(std::stoll(e->s)))); }
            catch (const std::out_of_range&) { error("العدد الصحيح خارج نطاق 64 بت — استعمل مبلغ(\"...\") أو عدداً عشرياً", l); }
        } break;
        case N::Float: emit(Op::PUSHK, l, constant(Value::F(std::strtod(e->s.c_str(), nullptr)))); break;
        case N::Str: emit(Op::PUSHK, l, str(e->s)); break;
        case N::Bool: emit(e->s.empty() ? Op::FALSE_ : Op::TRUE_, l); break;
        case N::Nil: emit(Op::NIL, l); break;
        case N::Name: access(e->s, l, false); break;
        case N::List: for (auto& k : e->kids) expr(k.get()); emit(Op::LIST, l, (int)e->kids.size()); break;
        case N::Dict: for (auto& k : e->kids) expr(k.get()); emit(Op::DICT, l, (int)e->kids.size() / 2); break;
        case N::Unary:
            if (e->s == "-" && e->kids[0]->n == N::Int && e->kids[0]->s == "9223372036854775808") { emit(Op::PUSHK, l, constant(Value::I(INT64_MIN))); break; }
            expr(e->kids[0].get()); emit(e->s == "-" ? Op::NEG : Op::NOT_, l); break;
        case N::Logic: { expr(e->kids[0].get()); size_t j = emit(e->s == "و" ? Op::JFK : Op::JTK, l); emit(Op::POP, l); expr(e->kids[1].get()); patch(j); } break;
        case N::Binary: {
            expr(e->kids[0].get()); expr(e->kids[1].get());
            static const std::unordered_map<string, Op> ops = {{"+", Op::ADD}, {"-", Op::SUB}, {"*", Op::MUL}, {"/", Op::DIV}, {"//", Op::IDIV}, {"%", Op::MOD}, {"أس", Op::POW},
                {"==", Op::EQ}, {"!=", Op::NE}, {"<", Op::LT}, {"<=", Op::LE}, {">", Op::GT}, {">=", Op::GE}, {"في", Op::IN_OP}, {"ليس في", Op::IN_OP}};
            emit(ops.at(e->s), l); if (e->s == "ليس في") emit(Op::NOT_, l);
        } break;
        case N::Attr: expr(e->kids[0].get()); emit(Op::GETATTR, l, str(e->s)); break;
        case N::Index: expr(e->kids[0].get()); expr(e->kids[1].get()); emit(Op::INDEX, l); break;
        case N::Call: {
            Node* f = e->kids[0].get(); int argc = (int)e->kids.size() - 1;
            bool isSuper = f->n == N::Attr && f->kids[0]->n == N::Name && f->kids[0]->s == "الأصل";
            if (!e->params.empty()) {
                if (isSuper) { if (!sc || !sc->method) error("الأصل متاحة داخل دوال الأصناف فقط", l); emit(Op::SUPERGET, l, str(f->s)); }
                else expr(f);
                for (int i = 1; i <= argc; ++i) expr(e->kids[i].get());
                auto names = make<List>(); Value holder = Value::O(names); int k = constant(holder);
                for (auto& n : e->params) names->v.push_back(S(n));
                emit(Op::CALLKW, l, argc, k); break;
            }
            if (isSuper) {
                if (!sc || !sc->method) error("الأصل متاحة داخل دوال الأصناف فقط", l);
                for (int i = 1; i <= argc; ++i) expr(e->kids[i].get());
                emit(Op::SUPER, l, str(f->s), argc); break;
            }
            if (f->n == N::Attr) { expr(f->kids[0].get()); for (int i = 1; i <= argc; ++i) expr(e->kids[i].get()); emit(Op::INVOKE, l, str(f->s), argc); break; }
            for (auto& k : e->kids) expr(k.get());
            emit(Op::CALL, l, argc); break;
        }
        case N::Lambda: function(e, "<مجهولة>", false); break;
        case N::Interp: for (auto& k : e->kids) expr(k.get()); emit(Op::CONCAT, l, (int)e->kids.size()); break;
        case N::Await:
            if (sc && !p->isAsync) error("انتظر تُستعمل داخل دالة غير_متزامن أو في المستوى الأعلى", l);
            expr(e->kids[0].get()); emit(Op::AWAIT, l); break;
        default: error("تعبير غير مدعوم", l);
        }
    }
    void function(Node* f, const string& name, bool method) {
        prog.protos.push_back(std::make_unique<Proto>());
        Proto* np = prog.protos.back().get();
        np->name = name; np->file = p->file; np->mod = mod;
        np->isGen = hasYield(f->body.get()); np->captures = hasNested(f->body.get()) || std::any_of(f->defaults.begin(), f->defaults.end(), [](const P& d) { return hasNested(d.get()); });
        np->isAsync = f->isAsync;
        if (f->isAsync) { if (np->isGen) error("الدالة غير المتزامنة لا تستعمل أنتج", f->line); if (method && name == "بناء") error("بناء لا يكون غير متزامن", f->line); np->isGen = true; }
        std::vector<string> tv = typeVars; tv.insert(tv.end(), f->tvars.begin(), f->tvars.end());
        std::vector<string> ptypes; for (auto& t : f->ptypes) ptypes.push_back(erase(t, tv)); string ret = erase(f->type, tv);
        Scope s{sc, np, {}, {}, {}, {}, ret, method || (sc && sc->method)};
        for (size_t i = 0; i < f->params.size(); ++i) {
            s.locals[f->params[i]] = (int)i; if (!ptypes[i].empty()) s.types[f->params[i]] = ptypes[i];
            np->localNames.push_back(f->params[i]);
            if (!f->defaults[i]) np->nreq = (int)i + 1;
        }
        np->nparams = (int)f->params.size();
        std::vector<string> names; std::set<string> outer; collect(f->body.get(), names, outer);
        for (auto& n : names) if (!outer.count(n) && !s.locals.count(n)) { s.locals[n] = (int)np->localNames.size(); np->localNames.push_back(n); }
        np->nlocals = (int)np->localNames.size(); s.outer = outer;
        Scope* os = sc; Proto* op = p; auto ol = std::move(loops); auto ot = std::move(tries); loops.clear(); tries.clear();
        sc = &s; p = np;
        for (size_t i = 0; i < f->params.size(); ++i) {
            if (f->defaults[i]) { size_t j = emit(Op::JARG, f->line, 0, (int)i); expr(f->defaults[i].get()); access(f->params[i], f->line, true); patch(j); }
            if (!ptypes[i].empty()) { access(f->params[i], f->line, false); emit(Op::CHECK, f->line, str(ptypes[i]), str(f->params[i])); emit(Op::POP, f->line); }
        }
        block(f->body.get());
        emit(Op::NIL, f->line);
        if (!ret.empty() && (!np->isGen || np->isAsync)) emit(Op::CHECK, f->line, str(ret), str("القيمة المرجعة من " + name));
        emit(Op::RET, f->line);
        sc = os; p = op; loops = std::move(ol); tries = std::move(ot);
        p->protos.push_back(np);
        emit(Op::CLOSURE, f->line, (int)p->protos.size() - 1);
    }
    // ---- الجمل ----
    static string erase(const string& type, const std::vector<string>& vars) {
        if (type.empty()) return type;
        string out, word; int skip = 0;  // الأصناف المعممة تُمحى وسائطها وقت التشغيل
        auto flush = [&] { if (word.empty()) return; bool isVar = std::find(vars.begin(), vars.end(), word) != vars.end(); if (!skip) out += isVar ? "أي" : word; word.clear(); };
        std::vector<bool> kept;
        for (char c : type) {
            if (c == '[') { flush(); bool keep = !skip && (ends(out, "قائمة") || ends(out, "قاموس")); kept.push_back(keep); if (keep) out += c; else ++skip; }
            else if (c == ']') { flush(); if (kept.back()) out += c; else --skip; kept.pop_back(); }
            else if (c == ',' || c == '?') { flush(); if (!skip) out += c; }
            else word += c;
        }
        flush(); return out;
    }
    static bool ends(const string& s, const string& x) { return s.size() >= x.size() && !s.compare(s.size() - x.size(), x.size(), x); }
    void classValues(const Pat& p, int line, int& n) { if (p.kind == Pat::Class) { access(p.s, line, false); ++n; } for (auto& i : p.items) classValues(*i, line, n); }
    std::shared_ptr<CPat> compilePattern(const Pat& x) {
        auto c = std::make_shared<CPat>(); c->kind = x.kind; c->rest = x.rest;
        if (x.kind == Pat::Lit) {
            if (x.lit == Tk::Int) { try { c->lit = Value::I(std::stoll(x.s)); } catch (const std::out_of_range&) { error("عدد خارج النطاق في النمط", 0); } }
            else if (x.lit == Tk::Float) c->lit = Value::F(std::strtod(x.s.c_str(), nullptr));
            else if (x.lit == Tk::Str) c->lit = p->consts[str(x.s)];
            else c->lit = x.s == "فارغ" ? Value() : Value::B(x.s == "صحيح");
        }
        for (auto& k : x.keys) c->keys.push_back(p->consts[str(k)]);
        for (auto& i : x.items) c->items.push_back(compilePattern(*i));
        return c;
    }
    void block(Node* b) { for (auto& s : b->kids) stmt(s.get()); }
    void unwind(size_t downTo, int line) {  // ينفذ أخيرا ويزيل المعالجات عند الخروج المبكر
        auto saved = tries;
        while (tries.size() > downTo) {
            TryCtx c = tries.back(); tries.pop_back();
            if (c.active) emit(Op::ENDTRY, line);
            if (c.fin) block(c.fin);
        }
        tries = saved;
    }
    void stmt(Node* s) {
        int l = s->line;
        switch (s->n) {
        case N::ExprStmt: expr(s->kids[0].get()); emit(Op::POP, l); break;
        case N::Assign: {
            Node* t = s->kids[0].get(); Node* v = s->kids[1].get();
            if (t->n == N::Name) {
                auto& consts = sc ? sc->consts : gconsts;
                if (consts.count(t->s)) error("لا يمكن تغيير الثابت: " + t->s, l);
                if (s->isConst) consts.insert(t->s);
                if (!s->type.empty()) (sc ? sc->types : gtypes)[t->s] = erase(s->type, typeVars);
                staticType(v, declared(t->s), l);
                expr(v); store(t->s, l);
            } else if (t->n == N::Attr) { expr(t->kids[0].get()); expr(v); emit(Op::SETATTR, l, str(t->s)); }
            else { expr(t->kids[0].get()); expr(t->kids[1].get()); expr(v); emit(Op::SETINDEX, l); }
        } break;
        case N::AugAssign: {
            Node* t = s->kids[0].get();
            Op op = s->s == "+" ? Op::ADD : s->s == "-" ? Op::SUB : s->s == "*" ? Op::MUL : Op::DIV;
            if (t->n == N::Name) {
                if (sc && !sc->locals.count(t->s) && !sc->outer.count(t->s)) error("\"" + t->s + "\" متغير خارجي؛ اكتب \"خارجي " + t->s + "\" لتعديله", l);
                if ((sc ? sc->consts : gconsts).count(t->s)) error("لا يمكن تغيير الثابت: " + t->s, l);
                access(t->s, l, false); expr(s->kids[1].get()); emit(op, l); store(t->s, l);
            } else if (t->n == N::Attr) {
                expr(t->kids[0].get()); emit(Op::DUP, l); emit(Op::GETATTR, l, str(t->s)); expr(s->kids[1].get()); emit(op, l); emit(Op::SETATTR, l, str(t->s));
            } else {
                expr(t->kids[0].get()); expr(t->kids[1].get()); emit(Op::DUP2, l); emit(Op::INDEX, l); expr(s->kids[1].get()); emit(op, l); emit(Op::SETINDEX, l);
            }
        } break;
        case N::If: {
            expr(s->kids[0].get()); size_t f = emit(Op::JF, l); block(s->body.get());
            if (s->other) { size_t e = emit(Op::JMP, l); patch(f); block(s->other.get()); patch(e); } else patch(f);
        } break;
        case N::While: {
            int start = (int)p->code.size(); expr(s->kids[0].get()); size_t out = emit(Op::JF, l);
            loops.push_back({{}, {}, tries.size(), false}); block(s->body.get());
            for (auto c : loops.back().continues) p->code[c].a = start;
            emit(Op::JMP, l, start); patch(out);
            for (auto b : loops.back().breaks) patch(b);
            loops.pop_back();
        } break;
        case N::For: case N::Repeat: {
            Node* src = s->kids[0].get();
            if (s->n == N::For && src->n == N::Call && src->kids[0]->n == N::Name && src->kids[0]->s == "مدى" && isBuiltin("مدى") && src->kids.size() >= 2 && src->kids.size() <= 4) {
                for (size_t i = 1; i < src->kids.size(); ++i) expr(src->kids[i].get());
                emit(Op::RANGE, l, (int)src->kids.size() - 1);
            } else { expr(src); emit(s->n == N::For ? Op::ITER : Op::REPEAT, l); }
            int start = (int)p->code.size(); size_t out = emit(Op::NEXT, l);
            if (s->n == N::For) store(s->s, l); else emit(Op::POP, l);
            loops.push_back({{}, {}, tries.size(), true}); block(s->body.get());
            for (auto c : loops.back().continues) p->code[c].a = start;
            emit(Op::JMP, l, start);
            for (auto b : loops.back().breaks) patch(b);
            patch(out); emit(Op::POP, l); loops.pop_back();
        } break;
        case N::Break: case N::Continue: {
            if (loops.empty()) error(string(s->n == N::Break ? "توقف" : "تابع") + " خارج حلقة", l);
            unwind(loops.back().tries, l);
            size_t j = emit(Op::JMP, l);
            (s->n == N::Break ? loops.back().breaks : loops.back().continues).push_back(j);
        } break;
        case N::Return: {
            if (!sc) error("أرجع خارج دالة", l);
            if (!s->kids.empty()) expr(s->kids[0].get()); else emit(Op::NIL, l);
            if (!sc->returnType.empty() && (!p->isGen || p->isAsync)) emit(Op::CHECK, l, str(sc->returnType), str("القيمة المرجعة من " + p->name));
            unwind(0, l);
            emit(Op::RET, l);
        } break;
        case N::Yield: if (!sc) error("أنتج خارج دالة", l); expr(s->kids[0].get()); emit(Op::YIELD, l); break;
        case N::Throw: expr(s->kids[0].get()); emit(Op::THROW, l); break;
        case N::Nonlocal: if (!sc) error("خارجي تستعمل داخل دالة", l); break;
        case N::Func: function(s, s->s, false); store(s->s, l); break;
        case N::Interface: {
            emit(Op::INTERFACE, l, str(s->s));
            for (auto& m : s->kids) emit(Op::IMETHOD, m->line, str(m->s), (int)m->params.size());
            store(s->s, l);
        } break;
        case N::Match: {
            expr(s->kids[0].get()); std::vector<size_t> ends;
            for (size_t i = 1; i < s->kids.size(); ++i) {
                Node* c = s->kids[i].get(); int n = 0; classValues(*c->pat, c->line, n);
                p->patterns.push_back(compilePattern(*c->pat));
                emit(Op::MATCH, c->line, (int)p->patterns.size() - 1, n);
                std::vector<size_t> next{emit(Op::JF, c->line)};
                std::vector<string> names; captures(*c->pat, names);
                for (size_t k = names.size(); k--;) store(names[k], c->line);
                if (!c->kids.empty()) { expr(c->kids[0].get()); next.push_back(emit(Op::JF, c->line)); }
                emit(Op::POP, c->line); block(c->body.get()); ends.push_back(emit(Op::JMP, c->line));
                for (auto x : next) patch(x);
            }
            emit(Op::POP, l); if (s->other) block(s->other.get());
            for (auto x : ends) patch(x);
        } break;
        case N::Class: {
            if (!s->item.empty()) access(s->item, l, false); else emit(Op::NIL, l);
            emit(Op::CLASS, l, str(s->s));
            { auto saved = typeVars; typeVars.insert(typeVars.end(), s->tvars.begin(), s->tvars.end());
              for (auto& m : s->body->kids) { function(m.get(), m->s, true); emit(Op::METHOD, m->line, str(m->s)); }
              typeVars = saved; }
            for (auto& i : s->implements) { access(i, l, false); emit(Op::IMPLEMENTS, l); }
            store(s->s, l);
        } break;
        case N::Try: {
            Node* fin = s->fin.get();
            size_t h = emit(Op::TRY, l);
            tries.push_back({fin, true}); block(s->body.get()); tries.pop_back();
            emit(Op::ENDTRY, l); if (fin) block(fin);
            std::vector<size_t> ends{emit(Op::JMP, l)};
            patch(h);  // الخطأ على قمة المكدس
            if (s->other) {
                store(s->s, l);
                if (fin) {
                    size_t h2 = emit(Op::TRY, l);
                    tries.push_back({fin, true}); block(s->other.get()); tries.pop_back();
                    emit(Op::ENDTRY, l); block(fin); ends.push_back(emit(Op::JMP, l));
                    patch(h2); block(fin); emit(Op::THROW, l, 1);
                } else block(s->other.get());
            } else { block(fin); emit(Op::THROW, l, 1); }
            for (auto e : ends) patch(e);
        } break;
        case N::Import: {
            emit(Op::IMPORT, l, str(s->s), s->item.empty() ? -1 : str(s->item));
            store(!s->alias.empty() ? s->alias : !s->item.empty() ? s->item : s->s, l);
        } break;
        default: error("جملة غير مدعومة", l);
        }
    }
public:
    std::vector<std::pair<string, int>> warnings;
    Compiler(Program& prog, Module* mod, std::set<string> builtins) : prog(prog), mod(mod), builtins(std::move(builtins)) {}
    Proto* compile(const string& source, const string& file) {
        P ast = Parser(lex(source)).program();
        std::vector<string> names; std::set<string> outer; collect(ast.get(), names, outer);
        gdefined.insert(names.begin(), names.end());
        for (auto& n : mod->names) if (mod->find(n)) gdefined.insert(n);
        prog.protos.push_back(std::make_unique<Proto>());
        Proto* main = prog.protos.back().get();
        main->name = "<الرئيسي>"; main->file = file; main->mod = mod; p = main;
        block(ast.get()); emit(Op::NIL, 0); emit(Op::RET, 0);
        for (auto& r : refs) if (!gdefined.count(r.first) && !builtins.count(r.first)) warnings.push_back(r);
        return main;
    }
};
}
