// حلقة مضيف AUI لـ C++
#include <iostream>
#include "aui.hpp"
using aui::Json;

static void utf8(std::string& o, uint32_t c) {
    if (c < 0x80) o += char(c); else if (c < 0x800) { o += char(0xC0 | c >> 6); o += char(0x80 | (c & 63)); }
    else if (c < 0x10000) { o += char(0xE0 | c >> 12); o += char(0x80 | ((c >> 6) & 63)); o += char(0x80 | (c & 63)); }
    else { o += char(0xF0 | c >> 18); o += char(0x80 | ((c >> 12) & 63)); o += char(0x80 | ((c >> 6) & 63)); o += char(0x80 | (c & 63)); }
}
struct Parser {
    const std::string& s; size_t p = 0; int depth = 0;
    explicit Parser(const std::string& s) : s(s) {}
    void ws() { while (p < s.size() && std::isspace((unsigned char)s[p])) ++p; }
    bool eat(char c) { ws(); if (p < s.size() && s[p] == c) { ++p; return true; } return false; }
    void need(char c) { if (!eat(c)) throw std::invalid_argument("json"); }
    uint32_t hex4() { if (p + 4 > s.size()) throw std::invalid_argument("json"); uint32_t v = (uint32_t)std::stoul(s.substr(p, 4), nullptr, 16); p += 4; return v; }
    std::string text() {
        std::string o;
        while (p < s.size() && s[p] != '"') {
            if (s[p] != '\\') { o += s[p++]; continue; }
            if (++p >= s.size()) break;
            char e = s[p++];
            if (e == 'u') { uint32_t c = hex4(); if (c >= 0xD800 && c < 0xDC00 && s.compare(p, 2, "\\u") == 0) { p += 2; c = 0x10000 + ((c - 0xD800) << 10) + (hex4() - 0xDC00); } utf8(o, c); }
            else o += e == 'n' ? '\n' : e == 't' ? '\t' : e == 'r' ? '\r' : e == 'b' ? '\b' : e == 'f' ? '\f' : e;
        }
        need('"'); return o;
    }
    Json value() {
        if (++depth > 200) throw std::invalid_argument("depth");
        Json r;
        if (eat('{')) { r.kind = Json::Object; if (!eat('}')) { do { need('"'); std::string k = text(); need(':'); r.o[k] = value(); } while (eat(',')); need('}'); } }
        else if (eat('[')) { r.kind = Json::Array; if (!eat(']')) { do r.a.push_back(value()); while (eat(',')); need(']'); } }
        else if (eat('"')) r = Json(text());
        else if (s.compare(p, 4, "true") == 0) { p += 4; r = Json(true); }
        else if (s.compare(p, 5, "false") == 0) { p += 5; r = Json(false); }
        else if (s.compare(p, 4, "null") == 0) p += 4;
        else { size_t q = p; while (q < s.size() && std::string("+-0123456789.eE").find(s[q]) != std::string::npos) ++q; std::string n = s.substr(p, q - p); p = q;
            if (n.find_first_of(".eE") == std::string::npos) r = Json((long long)std::stoll(n)); else r = Json(std::stod(n)); }
        --depth; return r;
    }
};
static void write(std::string& o, const Json& v) {
    auto quote = [&](const std::string& s) { o += '"'; for (unsigned char c : s) { if (c == '"' || c == '\\') { o += '\\'; o += c; } else if (c < 32) { char b[8]; std::snprintf(b, 8, "\\u%04x", c); o += b; } else o += c; } o += '"'; };
    switch (v.kind) {
    case Json::Null: o += "null"; break;
    case Json::Bool: o += v.b ? "true" : "false"; break;
    case Json::Int: if (v.i > (1LL << 53) || v.i < -(1LL << 53)) o += "{\"$aui\": \"int\", \"v\": \"" + std::to_string(v.i) + "\"}"; else o += std::to_string(v.i); break;
    case Json::Float: { if (!std::isfinite(v.f)) throw std::runtime_error("non-finite"); char b[40]; std::snprintf(b, sizeof b, "%.17g", v.f); o += b; if (o.find_first_of(".e", o.size() - std::string(b).size()) == std::string::npos) o += ".0"; } break;
    case Json::String: quote(v.s); break;
    case Json::Array: { o += '['; bool first = true; for (const auto& x : v.a) { if (!first) o += ", "; first = false; write(o, x); } o += ']'; } break;
    case Json::Object: { o += '{'; bool first = true; for (const auto& x : v.o) { if (!first) o += ", "; first = false; quote(x.first); o += ": "; write(o, x.second); } o += '}'; } break;
    }
}
static Json dispatch(const std::string& method, const std::vector<Json>& params) {
    if (method == "aui.hello") { Json r; r.kind = Json::Object; r.o["protocol"] = Json("1.0"); r.o["language"] = Json("cpp"); return r; }
    if (method == "rpc.list") { Json r; r.kind = Json::Array; for (auto& f : aui::registry()) r.a.push_back(Json(f.first)); return r; }
    auto it = aui::registry().find(method);
    if (it == aui::registry().end()) throw std::runtime_error("unknown function: " + method);
    return it->second(params);
}
int main() {
    std::ios::sync_with_stdio(true);
    std::string line;
    while (std::getline(std::cin, line)) {
        Json request;
        try { Parser p(line); request = p.value(); } catch (const std::exception&) { continue; }
        if (request.kind != Json::Object || !request.o.count("id")) continue;
        std::string reply = "{\"jsonrpc\": \"2.0\", \"id\": "; write(reply, request.o["id"]);
        size_t mark = reply.size();
        try { reply += ", \"result\": "; Json r = dispatch(request.o["method"].s, request.o["params"].a); write(reply, r); }
        catch (const std::exception& e) { reply.resize(mark); reply += ", \"error\": {\"code\": -32000, \"message\": "; write(reply, Json(std::string(e.what()))); reply += "}"; }
        std::cout << reply << "}" << std::endl;
    }
}
