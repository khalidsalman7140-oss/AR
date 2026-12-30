// مضيف AUI 1.0 لـ Rust (بلا حزم خارجية). في ملفك:
//   use super::Json;
//   pub fn exports() -> Vec<(&'static str, super::Function)> { vec![("اسم", دالة)] }
#![allow(dead_code)]
use std::io::{BufRead, Write};

#[derive(Clone, Debug)]
pub enum Json { Null, Bool(bool), Int(i64), Float(f64), Str(String), Arr(Vec<Json>), Obj(Vec<(String, Json)>) }
pub type Function = fn(&[Json]) -> Result<Json, String>;

impl Json {
    pub fn get(&self, key: &str) -> Option<&Json> { if let Json::Obj(o) = self { o.iter().find(|(k, _)| k == key).map(|(_, v)| v) } else { None } }
    pub fn int(&self) -> Result<i64, String> {
        match self { Json::Int(i) => Ok(*i), _ => match self.get("$aui") { Some(Json::Str(t)) if t == "int" => self.get("v").ok_or("int")?.str()?.parse().map_err(|_| "عدد خارج النطاق".to_string()), _ => Err("المتوقع عدد صحيح".into()) } }
    }
    pub fn float(&self) -> Result<f64, String> { match self { Json::Int(i) => Ok(*i as f64), Json::Float(f) => Ok(*f), _ => Err("المتوقع عدد".into()) } }
    pub fn str(&self) -> Result<String, String> {
        match self { Json::Str(s) => Ok(s.clone()), _ => match self.get("$aui") { Some(Json::Str(t)) if t == "decimal" => self.get("v").ok_or("decimal")?.str(), _ => Err("المتوقع نص".into()) } }
    }
    pub fn list(&self) -> Result<&[Json], String> { if let Json::Arr(a) = self { Ok(a) } else { Err("المتوقع قائمة".into()) } }
}

mod user;

struct Parser<'a> { s: &'a [char], p: usize, depth: u32 }
impl Parser<'_> {
    fn ws(&mut self) { while self.p < self.s.len() && self.s[self.p].is_whitespace() { self.p += 1; } }
    fn eat(&mut self, c: char) -> bool { self.ws(); if self.p < self.s.len() && self.s[self.p] == c { self.p += 1; true } else { false } }
    fn next(&mut self) -> Option<char> { let c = self.s.get(self.p).copied(); self.p += 1; c }
    fn hex4(&mut self) -> Option<u32> { let t: String = self.s.get(self.p..self.p + 4)?.iter().collect(); self.p += 4; u32::from_str_radix(&t, 16).ok() }
    fn text(&mut self) -> Option<String> {
        let mut o = String::new();
        loop {
            match self.next()? {
                '"' => return Some(o),
                '\\' => match self.next()? {
                    'n' => o.push('\n'), 't' => o.push('\t'), 'r' => o.push('\r'), 'b' => o.push('\u{8}'), 'f' => o.push('\u{c}'),
                    'u' => { let mut c = self.hex4()?; if (0xD800..0xDC00).contains(&c) { self.p += 2; c = 0x10000 + ((c - 0xD800) << 10) + (self.hex4()?.checked_sub(0xDC00)?); } o.push(char::from_u32(c)?) }
                    x => o.push(x),
                },
                c => o.push(c),
            }
        }
    }
    fn value(&mut self) -> Option<Json> {
        self.depth += 1; if self.depth > 200 { return None; }
        let r = if self.eat('{') {
            let mut o = Vec::new();
            if !self.eat('}') { loop { if !self.eat('"') { return None; } let k = self.text()?; if !self.eat(':') { return None; } o.push((k, self.value()?)); if !self.eat(',') { break; } } if !self.eat('}') { return None; } }
            Json::Obj(o)
        } else if self.eat('[') {
            let mut a = Vec::new();
            if !self.eat(']') { loop { a.push(self.value()?); if !self.eat(',') { break; } } if !self.eat(']') { return None; } }
            Json::Arr(a)
        } else if self.eat('"') { Json::Str(self.text()?) } else {
            let start = self.p; while self.p < self.s.len() && (self.s[self.p].is_ascii_alphanumeric() || "+-.".contains(self.s[self.p])) { self.p += 1; }
            let t: String = self.s[start..self.p].iter().collect();
            match t.as_str() { "true" => Json::Bool(true), "false" => Json::Bool(false), "null" => Json::Null,
                _ => if t.contains(['.', 'e', 'E']) { Json::Float(t.parse().ok()?) } else { Json::Int(t.parse().ok()?) } }
        };
        self.depth -= 1; Some(r)
    }
}
fn quote(o: &mut String, s: &str) { o.push('"'); for c in s.chars() { match c { '"' | '\\' => { o.push('\\'); o.push(c) } c if (c as u32) < 32 => o.push_str(&format!("\\u{:04x}", c as u32)), c => o.push(c) } } o.push('"'); }
fn write(o: &mut String, v: &Json) {
    match v {
        Json::Null => o.push_str("null"), Json::Bool(b) => o.push_str(if *b { "true" } else { "false" }),
        Json::Int(i) => if i.unsigned_abs() > (1u64 << 53) { o.push_str(&format!("{{\"$aui\": \"int\", \"v\": \"{}\"}}", i)) } else { o.push_str(&i.to_string()) },
        Json::Float(f) => if f.is_finite() { o.push_str(&format!("{:?}", f)) } else { o.push_str("null") },
        Json::Str(s) => quote(o, s),
        Json::Arr(a) => { o.push('['); for (i, x) in a.iter().enumerate() { if i > 0 { o.push_str(", "); } write(o, x); } o.push(']'); }
        Json::Obj(m) => { o.push('{'); for (i, (k, x)) in m.iter().enumerate() { if i > 0 { o.push_str(", "); } quote(o, k); o.push_str(": "); write(o, x); } o.push('}'); }
    }
}
fn main() {
    std::panic::set_hook(Box::new(|_| {}));
    let exports = user::exports();
    for line in std::io::stdin().lock().lines() {
        let Ok(line) = line else { break };
        let chars: Vec<char> = line.chars().collect();
        let Some(request) = (Parser { s: &chars, p: 0, depth: 0 }).value() else { continue };
        let (Some(id), Some(Json::Str(method))) = (request.get("id"), request.get("method")) else { continue };
        let params: &[Json] = match request.get("params") { Some(Json::Arr(a)) => a, _ => &[] };
        let result = match method.as_str() {
            "aui.hello" => Ok(Json::Obj(vec![("protocol".into(), Json::Str("1.0".into())), ("language".into(), Json::Str("rust".into()))])),
            "rpc.list" => Ok(Json::Arr(exports.iter().map(|(n, _)| Json::Str(n.to_string())).collect())),
            name => match exports.iter().find(|(n, _)| *n == name) {
                Some((_, f)) => std::panic::catch_unwind(|| f(params)).unwrap_or_else(|_| Err("panic في دالتك".into())),
                None => Err(format!("دالة غير موجودة: {}", name)),
            },
        };
        let mut o = String::from("{\"jsonrpc\": \"2.0\", \"id\": "); write(&mut o, id);
        match result { Ok(v) => { o.push_str(", \"result\": "); write(&mut o, &v) } Err(e) => { o.push_str(", \"error\": {\"code\": -32000, \"message\": "); quote(&mut o, &e); o.push('}') } }
        o.push('}');
        let mut out = std::io::stdout().lock(); let _ = writeln!(out, "{}", o); let _ = out.flush();
    }
}
