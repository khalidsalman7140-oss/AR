// ARAB 2 — المحلل النحوي: من الرموز إلى شجرة AST
#pragma once
#include "lexer.hpp"

namespace arab {
struct Node; using P = std::unique_ptr<Node>;
// نمط المطابقة
struct Pat {
    enum Kind { Any, Capture, Lit, List, Dict, Class, Or } kind = Any;
    string s; Tk lit = Tk::Str; std::vector<std::shared_ptr<Pat>> items; std::vector<string> keys; int rest = -1;
};
using PP = std::shared_ptr<Pat>;
inline void captures(const Pat& p, std::vector<string>& out) { if (p.kind == Pat::Capture) out.push_back(p.s); for (auto& i : p.items) captures(*i, out); }
enum class N { Int, Float, Str, Bool, Nil, Name, List, Dict, Unary, Binary, Logic, Call, Attr, Index, Lambda,
               ExprStmt, Assign, AugAssign, If, While, For, Repeat, Func, Class, Return, Break, Continue,
               Try, Throw, Yield, Import, Nonlocal, Block, Interp, Await, Match, Case, Interface };
struct Node {
    N n; int line; string s, type, alias, item; std::vector<P> kids; std::vector<string> params, ptypes;
    std::vector<P> defaults; P body, other, fin; bool isConst = false, isDecl = false, isAsync = false;
    std::vector<string> tvars, implements; PP pat;
    Node(N n, int l) : n(n), line(l) {}
};

class Parser {
    std::vector<Token> t; size_t p = 0; int depth = 0;
    Token& cur() { return t[p]; }
    bool is(const char* s) { return (cur().t == Tk::Sym || cur().t == Tk::Kw) && cur().s == s; }
    bool eat(const char* s) { if (is(s)) { ++p; return true; } return false; }
    void expect(const char* s, const char* why = nullptr) {
        if (!eat(s)) fail(why ? string(why) : string("يتوقع \"") + s + "\" ووجد \"" + cur().s + "\"");
    }
    [[noreturn]] void fail(const string& m) { throw CompileError(m, cur().line); }
    string name(const char* why) { if (cur().t != Tk::Name) fail(why); return t[p++].s; }
    string member() { if (cur().t != Tk::Name && cur().t != Tk::Kw) fail("يتوقع اسم السمة بعد \".\""); return t[p++].s; }
    P mk(N n) { return std::make_unique<Node>(n, cur().line); }
    struct Guard { Parser& s; Guard(Parser& s) : s(s) { if (++s.depth > 400) s.fail("تداخل الشيفرة أعمق من الحد"); } ~Guard() { --s.depth; } };

    string typeName() {
        string x;
        if (cur().t == Tk::Name || is("فارغ") || is("دالة")) x = t[p++].s; else fail("يتوقع اسم نوع");
        if (eat("[")) { Guard g(*this); x += "[" + typeName(); while (eat(",")) x += "," + typeName(); expect("]"); x += "]"; }
        if (eat("?")) x += "?";
        return x;
    }
    P block() {
        Guard g(*this);
        expect(":", "يتوقع \":\"");
        if (cur().t != Tk::Newline) fail("يتوقع سطرًا جديدًا بعد النقطتين \":\"");
        ++p;
        if (cur().t != Tk::Indent) fail("يتوقع إزاحة (مسافات بادئة) بعد النقطتين \":\"");
        ++p;
        P b = mk(N::Block);
        while (cur().t != Tk::Dedent && cur().t != Tk::End) b->kids.push_back(statement());
        if (cur().t == Tk::Dedent) ++p;
        return b;
    }
    void endLine() {
        if (cur().t == Tk::Newline) ++p;
        else if (cur().t != Tk::End && cur().t != Tk::Dedent) fail("يتوقع نهاية السطر بعد الجملة");
    }
    void params(Node& f) {
        expect("(", "يتوقع \"(\" بعد الاسم");
        bool hadDefault = false;
        while (!eat(")")) {
            string nm = name("يتوقع اسم معامل");
            for (auto& x : f.params) if (x == nm) fail("اسم معامل مكرر: " + nm);
            f.params.push_back(nm);
            f.ptypes.push_back(eat(":") ? typeName() : "");
            if (eat("=")) { f.defaults.push_back(expr()); hadDefault = true; }
            else { if (hadDefault) fail("المعاملات ذات القيمة الافتراضية تأتي أخيراً"); f.defaults.push_back(nullptr); }
            if (!eat(",")) { expect(")"); break; }
        }
        if (eat("->")) f.type = typeName();
    }
    void typeParams(Node& n) { if (eat("[")) { do n.tvars.push_back(name("يتوقع اسم متغير نوع")); while (eat(",")); expect("]"); } }
    bool word(const char* w, size_t at) { return t[at].t == Tk::Name && t[at].s == w; }
    bool lineEndsWithColon() {
        size_t q = p; while (t[q].t != Tk::Newline && t[q].t != Tk::End) ++q;
        return q > p && t[q - 1].t == Tk::Sym && t[q - 1].s == ":";
    }
    void openBlock() {
        expect(":", "يتوقع \":\"");
        if (cur().t != Tk::Newline || t[p + 1].t != Tk::Indent) fail("يتوقع كتلة بإزاحة بعد \":\"");
        p += 2;
    }
    void closeBlock() { if (cur().t == Tk::Dedent) ++p; }
    PP pattern() {
        Guard g(*this); PP first = simplePattern();
        if (!is("أو")) return first;
        PP o = std::make_shared<Pat>(); o->kind = Pat::Or; o->items.push_back(first);
        while (eat("أو")) o->items.push_back(simplePattern());
        std::vector<string> c; captures(*o, c); if (!c.empty()) fail("لا تُلتقط أسماء داخل بدائل \"أو\"");
        return o;
    }
    PP simplePattern() {
        PP r = std::make_shared<Pat>(); Token k = cur();
        auto lit = [&](Tk type, const string& s) { r->kind = Pat::Lit; r->lit = type; r->s = s; return r; };
        if (is("-") && (t[p + 1].t == Tk::Int || t[p + 1].t == Tk::Float)) { p += 2; return lit(t[p - 1].t, "-" + t[p - 1].s); }
        if (k.t == Tk::Int || k.t == Tk::Float || k.t == Tk::Str) { ++p; return lit(k.t, k.s); }
        if (is("صحيح") || is("خطأ") || is("فارغ")) { ++p; return lit(Tk::Kw, k.s); }
        if (eat("[")) {
            r->kind = Pat::List;
            while (!eat("]")) {
                if (eat("*")) { if (r->rest >= 0) fail("باقٍ واحد فقط في النمط"); r->rest = (int)r->items.size(); PP c = std::make_shared<Pat>(); c->s = name("يتوقع اسماً بعد *"); c->kind = c->s == "_" ? Pat::Any : Pat::Capture; r->items.push_back(c); }
                else r->items.push_back(pattern());
                if (!eat(",")) { expect("]"); break; }
            }
            return r;
        }
        if (eat("{")) {
            r->kind = Pat::Dict;
            while (!eat("}")) { if (cur().t != Tk::Str) fail("مفتاح النمط نص"); r->keys.push_back(t[p++].s); expect(":"); r->items.push_back(pattern()); if (!eat(",")) { expect("}"); break; } }
            return r;
        }
        if (k.t != Tk::Name) fail("نمط غير معروف: " + k.s);
        ++p;
        if (eat("(")) {
            r->kind = Pat::Class; r->s = k.s;
            while (!eat(")")) { r->keys.push_back(member()); expect("=", "يتوقع اسم_السمة=نمط"); r->items.push_back(pattern()); if (!eat(",")) { expect(")"); break; } }
            return r;
        }
        r->kind = k.s == "_" ? Pat::Any : Pat::Capture; r->s = k.s; return r;
    }
    P matchStmt() {
        P m = mk(N::Match); ++p; m->kids.push_back(expr()); openBlock();
        while (cur().t != Tk::Dedent && cur().t != Tk::End) {
            if (eat("وإلا")) { m->other = block(); continue; }
            if (!word("حالة", p)) fail("داخل طابق يتوقع \"حالة\" أو \"وإلا\"");
            if (m->other) fail("\"وإلا\" تأتي أخيراً");
            P c = mk(N::Case); ++p; c->pat = pattern();
            std::vector<string> names; captures(*c->pat, names);
            for (size_t i = 0; i < names.size(); ++i) for (size_t j = i + 1; j < names.size(); ++j) if (names[i] == names[j]) fail("اسم مكرر في النمط: " + names[i]);
            if (eat("إذا")) c->kids.push_back(expr());
            c->body = block(); m->kids.push_back(std::move(c));
        }
        closeBlock(); return m;
    }
    P interfaceStmt() {
        P s = mk(N::Interface); ++p; s->s = name("يتوقع اسم الواجهة"); openBlock();
        while (cur().t != Tk::Dedent && cur().t != Tk::End) {
            if (!is("دالة")) fail("داخل الواجهة تُكتب تواقيع الدوال فقط");
            P f = mk(N::Func); ++p; f->s = name("يتوقع اسم الدالة"); typeParams(*f); params(*f); endLine(); s->kids.push_back(std::move(f));
        }
        closeBlock(); return s;
    }
    P function() {
        P f = mk(N::Func); ++p;
        f->s = name("يتوقع اسم الدالة");
        typeParams(*f);
        params(*f); f->body = block(); return f;
    }
    P ifStmt() {
        P s = mk(N::If); ++p; eat("كان");
        s->kids.push_back(expr()); s->body = block();
        if (eat("وإلا")) {
            if (is("إذا")) { s->other = mk(N::Block); s->other->kids.push_back(ifStmt()); }
            else s->other = block();
        }
        return s;
    }
    P statement() {
        Guard g(*this);
        if (cur().t == Tk::Indent) fail("إزاحة غير متوقعة");
        if (is("إذا")) return ifStmt();
        if (word("طابق", p) && lineEndsWithColon()) return matchStmt();
        if (word("واجهة", p) && t[p + 1].t == Tk::Name && lineEndsWithColon()) return interfaceStmt();
        if (word("غير_متزامن", p) && t[p + 1].s == "دالة") { ++p; P f = function(); f->isAsync = true; return f; }
        if (is("دالة") && t[p + 1].t == Tk::Name) return function();
        if (is("طالما")) { P s = mk(N::While); ++p; s->kids.push_back(expr()); s->body = block(); return s; }
        if (is("لكل")) {
            P s = mk(N::For); ++p; s->s = name("يتوقع اسم المتغير بعد لكل");
            expect("في", "يتوقع \"في\" في حلقة لكل"); s->kids.push_back(expr()); s->body = block(); return s;
        }
        if (is("كرر")) {
            P s = mk(N::Repeat); ++p; s->kids.push_back(expr());
            expect("مرات", "يتوقع \"مرات\" بعد عدد مرات الكرر"); s->body = block(); return s;
        }
        if (is("صنف")) {
            P s = mk(N::Class); ++p; s->s = name("يتوقع اسم الصنف");
            typeParams(*s);
            if (eat("يرث")) s->item = name("يتوقع اسم الصنف الأب");
            if (word("ينفذ", p)) { ++p; do s->implements.push_back(name("يتوقع اسم الواجهة")); while (eat(",")); }
            openBlock(); P b = mk(N::Block);
            while (cur().t != Tk::Dedent && cur().t != Tk::End) b->kids.push_back(statement());
            closeBlock();
            for (auto& m : b->kids) if (m->n != N::Func) throw CompileError("داخل الصنف تُعرَّف الدوال فقط", m->line);
            s->body = std::move(b); return s;
        }
        if (is("حاول")) {
            P s = mk(N::Try); ++p; s->body = block();
            if (eat("التقط")) { s->s = "خطأ_ملتقط"; if (cur().t == Tk::Name) s->s = t[p++].s; else if (eat("خطأ")) s->s = "خطأ"; s->other = block(); }
            if (eat("أخيرا")) s->fin = block();
            if (!s->other && !s->fin) throw CompileError("يتوقع \"التقط\" أو \"أخيرا\" بعد كتلة حاول", s->line);
            return s;
        }
        P s = simple(); endLine(); return s;
    }
    P simple() {
        if (is("أرجع")) { P s = mk(N::Return); ++p; if (cur().t != Tk::Newline && cur().t != Tk::End && cur().t != Tk::Dedent) s->kids.push_back(expr()); return s; }
        if (is("توقف")) { P s = mk(N::Break); ++p; return s; }
        if (is("تابع")) { P s = mk(N::Continue); ++p; return s; }
        if (is("ارم")) { P s = mk(N::Throw); ++p; s->kids.push_back(expr()); return s; }
        if (is("أنتج")) { P s = mk(N::Yield); ++p; s->kids.push_back(expr()); return s; }
        if (is("خارجي")) { P s = mk(N::Nonlocal); ++p; do s->params.push_back(name("يتوقع اسم متغير")); while (eat(",")); return s; }
        if (is("استورد")) {
            P s = mk(N::Import); ++p; eat("مكتبة"); s->s = name("يتوقع اسم المكتبة بعد استورد");
            if (eat("باسم")) s->alias = name("يتوقع اسمًا بعد باسم");
            return s;
        }
        if (is("من")) {
            P s = mk(N::Import); ++p; s->s = name("يتوقع اسم المكتبة");
            expect("استورد", "يتوقع \"استورد\" في جملة الاستيراد"); s->item = member();
            if (eat("باسم")) s->alias = name("يتوقع اسمًا بعد باسم");
            return s;
        }
        bool decl = false, cst = false;
        if (eat("اجعل")) decl = true; else if (eat("ثابت")) decl = cst = true;
        if (cur().t == Tk::Name && t[p + 1].s == ":" && t[p + 1].t == Tk::Sym) {
            P s = mk(N::Assign); P target = mk(N::Name); target->s = t[p].s; p += 2;
            s->type = typeName(); expect("="); s->isDecl = true; s->isConst = cst;
            s->kids.push_back(std::move(target)); s->kids.push_back(expr()); return s;
        }
        P e = expr();
        bool assignable = e->n == N::Name || e->n == N::Attr || e->n == N::Index;
        if (is("=")) {
            if (!assignable) fail("لا يمكن الإسناد إلى هذا التعبير");
            P s = mk(N::Assign); ++p; s->isDecl = decl; s->isConst = cst;
            s->kids.push_back(std::move(e)); s->kids.push_back(expr()); return s;
        }
        if (is("+=") || is("-=") || is("*=") || is("/=")) {
            if (!assignable) fail("لا يمكن الإسناد إلى هذا التعبير");
            P s = mk(N::AugAssign); s->s = t[p++].s.substr(0, 1);
            s->kids.push_back(std::move(e)); s->kids.push_back(expr()); return s;
        }
        if (decl) fail("يتوقع \"=\" بعد اجعل");
        P s = std::make_unique<Node>(N::ExprStmt, e->line); s->kids.push_back(std::move(e)); return s;
    }
    static int prec(const Token& k, bool notIn) {
        if (notIn) return 4;
        if (k.t != Tk::Sym && k.t != Tk::Kw) return 0;
        const string& s = k.s;
        if (s == "أو") return 1;
        if (s == "و") return 2;
        if (s == "==" || s == "!=" || s == "<" || s == ">" || s == "<=" || s == ">=" || s == "في") return 4;
        if (s == "+" || s == "-") return 5;
        if (s == "*" || s == "/" || s == "%" || s == "//") return 6;
        return 0;
    }
    P binary(int min) {
        Guard g(*this);
        P left = unary(min);
        int ops = 0;
        for (;;) {
            bool notIn = is("ليس") && t[p + 1].s == "في";
            int pr = prec(cur(), notIn);
            if (!pr || pr < min) return left;
            if (++ops > 2000) fail("تعبير أطول من الحد");
            P b = mk(pr <= 2 ? N::Logic : N::Binary);
            b->s = notIn ? "ليس في" : cur().s; p += notIn ? 2 : 1;
            b->kids.push_back(std::move(left)); b->kids.push_back(binary(pr + 1));
            left = std::move(b);
        }
    }
    P unary(int min) {
        if (is("ليس")) { if (min > 4) fail("استعمل الأقواس مع ليس"); P u = mk(N::Unary); u->s = "ليس"; ++p; u->kids.push_back(binary(4)); return u; }
        if (is("-")) { P u = mk(N::Unary); u->s = "-"; ++p; Guard g(*this); u->kids.push_back(unary(7)); return u; }
        if (word("انتظر", p) && t[p + 1].t == Tk::Name) { P a = mk(N::Await); ++p; Guard g(*this); a->kids.push_back(unary(7)); return a; }
        return power();
    }
    P power() {
        P base = postfix();
        if (is("**") || is("أس")) {
            P b = mk(N::Binary); b->s = "أس"; ++p; b->kids.push_back(std::move(base)); Guard g(*this); b->kids.push_back(unary(7)); return b;
        }
        return base;
    }
    void args(Node& c) { while (!eat(")")) {
        if ((cur().t == Tk::Name || cur().t == Tk::Kw) && t[p + 1].t == Tk::Sym && t[p + 1].s == "=") {
            for (auto& x : c.params) if (x == cur().s) fail("وسيط مسمى مكرر: " + x);
            c.params.push_back(cur().s); p += 2;
        } else if (!c.params.empty()) fail("الوسائط المسماة تأتي بعد الموضعية");
        c.kids.push_back(expr()); if (!eat(",")) { expect(")", "يتوقع \")\" في نهاية الوسائط"); break; } } }
    P postfix() {
        P e = primary(); int chain = 0;
        for (;;) {
            if (++chain > 2000) fail("تعبير أطول من الحد");
            if (is("(")) { P c = mk(N::Call); ++p; c->kids.push_back(std::move(e)); args(*c); e = std::move(c); }
            else if (is(".")) { P a = mk(N::Attr); ++p; a->s = member(); a->kids.push_back(std::move(e)); e = std::move(a); }
            else if (is("[")) { P x = mk(N::Index); ++p; x->kids.push_back(std::move(e)); x->kids.push_back(expr()); expect("]", "يتوقع \"]\" بعد الفهرس"); e = std::move(x); }
            else return e;
        }
    }
    P primary() {
        Token k = cur(); P e = mk(N::Nil);
        if (k.t == Tk::Int) { ++p; e->n = N::Int; e->s = k.s; return e; }
        if (k.t == Tk::Float) { ++p; e->n = N::Float; e->s = k.s; return e; }
        if (k.t == Tk::Str) { ++p; e->n = N::Str; e->s = k.s; return e; }
        if (k.t == Tk::Name) { ++p; e->n = N::Name; e->s = k.s; return e; }
        if (k.t == Tk::FStr) { ++p; return interpolate(k); }
        if (is("صحيح") && t[p + 1].s == "(") { ++p; e->n = N::Name; e->s = "صحيح"; return e; }
        if (eat("صحيح")) { e->n = N::Bool; e->s = "1"; return e; }
        if (eat("خطأ")) { e->n = N::Bool; return e; }
        if (eat("فارغ")) return e;
        if (is("دالة")) {  // دالة مجهولة: دالة(س): تعبير
            e->n = N::Lambda; ++p; params(*e); expect(":");
            e->body = mk(N::Block); P r = mk(N::Return); r->kids.push_back(expr()); e->body->kids.push_back(std::move(r)); return e;
        }
        if (eat("(")) { P x = expr(); expect(")"); return x; }
        if (eat("[")) {
            e->n = N::List;
            while (!eat("]")) { e->kids.push_back(expr()); if (!eat(",")) { expect("]", "يتوقع \"]\" في نهاية القائمة"); break; } }
            return e;
        }
        if (eat("{")) {
            e->n = N::Dict;
            while (!eat("}")) {
                e->kids.push_back(expr()); expect(":", "يتوقع \":\" بين المفتاح والقيمة في القاموس"); e->kids.push_back(expr());
                if (!eat(",")) { expect("}", "يتوقع \"}\" في نهاية القاموس"); break; }
            }
            return e;
        }
        fail("تعبير غير متوقع: " + k.s);
    }
    P expr() { return binary(1); }
    P interpolate(const Token& k) {
        P r = std::make_unique<Node>(N::Interp, k.line); string text; const string& s = k.s;
        auto flush = [&] { if (!text.empty()) { P x = std::make_unique<Node>(N::Str, k.line); x->s = text; r->kids.push_back(std::move(x)); text.clear(); } };
        for (size_t i = 0; i < s.size(); ++i) {
            if ((s[i] == '{' || s[i] == '}') && i + 1 < s.size() && s[i + 1] == s[i]) { text += s[i++]; continue; }
            if (s[i] == '}') throw CompileError("\"}\" زائدة في النص المنسق (اكتب }} )", k.line);
            if (s[i] != '{') { text += s[i]; continue; }
            size_t j = i + 1; int open = 1; char quote = 0;
            for (; j < s.size(); ++j) { char c = s[j]; if (quote) { if (c == quote) quote = 0; } else if (c == '"' || c == '\'') quote = c; else if (c == '{') ++open; else if (c == '}' && !--open) break; }
            if (j >= s.size()) throw CompileError("\"{\" غير مغلقة في النص المنسق", k.line);
            flush();
            auto toks = lex(s.substr(i + 1, j - i - 1)); for (auto& tk : toks) tk.line = k.line;
            if (toks.size() < 2 || toks[0].t == Tk::Indent) throw CompileError("تعبير فارغ أو غير صالح داخل {}", k.line);
            Parser sub(std::move(toks)); sub.depth = depth + 1; r->kids.push_back(sub.expr());
            if (sub.cur().t != Tk::Newline) throw CompileError("تعبير غير صالح داخل {}", k.line);
            i = j;
        }
        flush(); return r;
    }
public:
    explicit Parser(std::vector<Token> toks) : t(std::move(toks)) {}
    P program() { P b = mk(N::Block); while (cur().t != Tk::End) b->kids.push_back(statement()); return b; }
};
}
