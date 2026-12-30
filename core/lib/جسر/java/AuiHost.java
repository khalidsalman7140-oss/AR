// مضيف AUI 1.0 لجافا: يستدعي الدوال العامة الساكنة في صنفك، وتُعاد الكائنات مراجعَ
import java.io.*;
import java.lang.reflect.*;
import java.math.*;
import java.nio.charset.StandardCharsets;
import java.util.*;

public class AuiHost {
    static final Map<Long, Object> refs = new HashMap<>();
    static long counter = 0;

    public static void main(String[] args) throws Exception {
        PrintStream out = new PrintStream(new FileOutputStream(FileDescriptor.out), true, "UTF-8");
        System.setOut(System.err);
        Class<?> target = Class.forName(args[0]);
        BufferedReader in = new BufferedReader(new InputStreamReader(System.in, StandardCharsets.UTF_8));
        for (String line; (line = in.readLine()) != null; ) {
            Map<?, ?> request;
            try { request = (Map<?, ?>) new Parser(line).document(); if (request.get("id") == null) continue; }
            catch (Exception e) { continue; }
            StringBuilder b = new StringBuilder("{\"jsonrpc\": \"2.0\", \"id\": ");
            write(b, request.get("id"), 0);
            int mark = b.length();
            try {
                Object result = dispatch(target, (String) request.get("method"), (List<?>) untag(request.get("params")));
                b.append(", \"result\": "); write(b, result, 0);
            } catch (Throwable error) {
                Throwable cause = error instanceof InvocationTargetException ? error.getCause() : error;
                b.setLength(mark); b.append(", \"error\": {\"code\": -32000, \"message\": "); quote(b, cause.getClass().getSimpleName() + ": " + cause.getMessage());
                b.append(", \"data\": {\"type\": "); quote(b, cause.getClass().getName()); b.append("}}");
            }
            out.print(b.append("}\n")); out.flush();
        }
    }

    static Object dispatch(Class<?> target, String method, List<?> params) throws Throwable {
        switch (method) {
            case "aui.hello": return new LinkedHashMap<>(Map.of("protocol", "1.0", "language", "java", "version", System.getProperty("java.version")));
            case "rpc.list": {
                TreeSet<String> names = new TreeSet<>();
                for (Method m : target.getDeclaredMethods()) if (Modifier.isStatic(m.getModifiers()) && Modifier.isPublic(m.getModifiers()) && !m.getName().equals("main")) names.add(m.getName());
                return new ArrayList<>(names);
            }
            case "aui.release": refs.remove(((Number) params.get(0)).longValue()); return null;
            case "aui.call": return invoke(object(params).getClass(), object(params), (String) params.get(1), params.subList(2, params.size()));
            case "aui.get": return object(params).getClass().getField((String) params.get(1)).get(object(params));
            default: return invoke(target, null, method, params);
        }
    }
    // يفك الوسوم في أي عمق
    static Object untag(Object v) {
        if (v instanceof List) { List<Object> l = new ArrayList<>(); for (Object x : (List<?>) v) l.add(untag(x)); return l; }
        if (!(v instanceof Map)) return v;
        Map<?, ?> m = (Map<?, ?>) v;
        Object tag = m.get("$aui");
        if ("ref".equals(tag)) { Object o = refs.get(((Number) m.get("id")).longValue()); if (o == null) throw new IllegalArgumentException("مرجع مجهول"); return o; }
        if ("int".equals(tag)) return new BigInteger((String) m.get("v"));
        if ("decimal".equals(tag)) return new BigDecimal((String) m.get("v"));
        Map<String, Object> out = new LinkedHashMap<>();
        if ("map".equals(tag)) for (Object pair : (List<?>) m.get("v")) out.put(String.valueOf(((List<?>) pair).get(0)), untag(((List<?>) pair).get(1)));
        else for (Map.Entry<?, ?> e : m.entrySet()) out.put(String.valueOf(e.getKey()), untag(e.getValue()));
        return out;
    }
    static Object object(List<?> params) {
        Object o = refs.get(((Number) params.get(0)).longValue());
        if (o == null) throw new IllegalArgumentException("مرجع مجهول");
        return o;
    }
    static Object invoke(Class<?> type, Object self, String name, List<?> params) throws Throwable {
        for (Method m : type.getMethods()) {
            if (!m.getName().equals(name) || m.getParameterCount() != params.size() || m.getDeclaringClass() == Object.class) continue;
            if (self == null && !Modifier.isStatic(m.getModifiers())) continue;
            Object[] args = new Object[params.size()];
            try { for (int i = 0; i < args.length; i++) args[i] = convert(params.get(i), m.getParameterTypes()[i]); }
            catch (IllegalArgumentException | ClassCastException | ArithmeticException mismatch) { continue; }
            m.setAccessible(true);
            return m.invoke(self, args);
        }
        throw new NoSuchMethodException("لا دالة " + name + " تقبل هذه الوسائط");
    }
    static Object convert(Object v, Class<?> t) {
        if (v == null) { if (t.isPrimitive()) throw new IllegalArgumentException(); return null; }
        if (v instanceof Number) {
            Number n = (Number) v;
            boolean whole = !(v instanceof Double);
            if ((t == int.class || t == Integer.class) && whole) return new BigInteger(n.toString()).intValueExact();
            if ((t == long.class || t == Long.class) && whole) return new BigInteger(n.toString()).longValueExact();
            if (t == double.class || t == Double.class) return n.doubleValue();
            if (t == BigDecimal.class) return new BigDecimal(n.toString());
            if (t == BigInteger.class && whole) return new BigInteger(n.toString());
            if (t == Object.class) return v;
            throw new IllegalArgumentException();
        }
        if ((t == boolean.class && v instanceof Boolean) || t.isInstance(v)) return v;
        throw new IllegalArgumentException();
    }
    static void write(StringBuilder b, Object v, int depth) {
        if (depth > 100) throw new IllegalStateException("بنية أعمق من الحد");
        if (v == null) b.append("null");
        else if (v instanceof Boolean) b.append(v);
        else if (v instanceof String || v instanceof Character) quote(b, v.toString());
        else if (v instanceof BigDecimal) { b.append("{\"$aui\": \"decimal\", \"v\": \""); b.append(((BigDecimal) v).toPlainString()).append("\"}"); }
        else if (v instanceof Integer || v instanceof Short || v instanceof Byte) b.append(v);
        else if (v instanceof Long || v instanceof BigInteger) {
            if (new BigInteger(v.toString()).abs().bitLength() > 53) b.append("{\"$aui\": \"int\", \"v\": \"").append(v).append("\"}"); else b.append(v);
        } else if (v instanceof Double || v instanceof Float) {
            double d = ((Number) v).doubleValue(); if (!Double.isFinite(d)) throw new IllegalStateException("عدد غير محدود"); b.append(d);
        } else if (v instanceof Map) {
            Map<?, ?> m = (Map<?, ?>) v; boolean reserved = m.containsKey("$aui"); b.append(reserved ? "{\"$aui\": \"map\", \"v\": [" : "{"); int i = 0;
            for (Map.Entry<?, ?> e : m.entrySet()) { if (i++ > 0) b.append(", "); if (reserved) b.append('['); quote(b, String.valueOf(e.getKey())); b.append(reserved ? ", " : ": "); write(b, e.getValue(), depth + 1); if (reserved) b.append(']'); }
            b.append(reserved ? "]}" : "}");
        } else if (v instanceof Iterable) {
            b.append('['); int i = 0; for (Object x : (Iterable<?>) v) { if (i++ > 0) b.append(", "); write(b, x, depth + 1); } b.append(']');
        } else if (v.getClass().isArray()) {
            b.append('['); for (int i = 0; i < Array.getLength(v); i++) { if (i > 0) b.append(", "); write(b, Array.get(v, i), depth + 1); } b.append(']');
        } else {
            refs.put(++counter, v); b.append("{\"$aui\": \"ref\", \"id\": ").append(counter).append(", \"type\": "); quote(b, v.getClass().getSimpleName()); b.append('}');
        }
    }
    static void quote(StringBuilder b, String s) {
        b.append('"');
        for (char c : s.toCharArray()) { if (c == '"' || c == '\\') b.append('\\').append(c); else if (c < 32) b.append(String.format("\\u%04x", (int) c)); else b.append(c); }
        b.append('"');
    }
    static final class Parser {
        final String s; int p, depth;
        Parser(String s) { this.s = s; }
        Object document() { Object v = value(); ws(); if (p != s.length()) throw new IllegalArgumentException(); return v; }
        void ws() { while (p < s.length() && Character.isWhitespace(s.charAt(p))) p++; }
        boolean eat(char c) { ws(); if (p < s.length() && s.charAt(p) == c) { p++; return true; } return false; }
        void need(char c) { if (!eat(c)) throw new IllegalArgumentException(); }
        Object value() {
            if (++depth > 200) throw new IllegalArgumentException();
            try {
                if (eat('{')) { Map<String, Object> m = new LinkedHashMap<>(); if (eat('}')) return m; do { need('"'); String k = string(); need(':'); m.put(k, value()); } while (eat(',')); need('}'); return m; }
                if (eat('[')) { List<Object> l = new ArrayList<>(); if (eat(']')) return l; do l.add(value()); while (eat(',')); need(']'); return l; }
                if (eat('"')) return string();
                if (s.startsWith("true", p)) { p += 4; return true; }
                if (s.startsWith("false", p)) { p += 5; return false; }
                if (s.startsWith("null", p)) { p += 4; return null; }
                int start = p; while (p < s.length() && "+-0123456789.eE".indexOf(s.charAt(p)) >= 0) p++;
                String n = s.substring(start, p);
                if (n.indexOf('.') >= 0 || n.indexOf('e') >= 0 || n.indexOf('E') >= 0) return Double.parseDouble(n);
                return Long.parseLong(n);
            } finally { depth--; }
        }
        String string() {
            StringBuilder b = new StringBuilder();
            while (true) {
                char c = s.charAt(p++);
                if (c == '"') return b.toString();
                if (c != '\\') { b.append(c); continue; }
                char e = s.charAt(p++);
                if (e == 'u') { b.append((char) Integer.parseInt(s.substring(p, p + 4), 16)); p += 4; }
                else b.append(e == 'n' ? '\n' : e == 't' ? '\t' : e == 'r' ? '\r' : e == 'b' ? '\b' : e == 'f' ? '\f' : e);
            }
        }
    }
}
