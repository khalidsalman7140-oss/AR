// مضيف AUI 1.0 لـ C#: الدوال العامة الساكنة في أصنافك، وتُعاد الكائنات مراجعَ
using System;
using System.Collections;
using System.Collections.Generic;
using System.Linq;
using System.Reflection;
using System.Text;
using System.Text.Encodings.Web;
using System.Text.Json;
using System.Text.Json.Nodes;

static class AuiHost
{
    static readonly Dictionary<long, object> refs = new();
    static long counter;
    const long Safe = 1L << 53;

    static void Main()
    {
        var stdout = new System.IO.StreamWriter(Console.OpenStandardOutput(), new UTF8Encoding(false)) { AutoFlush = true, NewLine = "\n" };
        var stdin = new System.IO.StreamReader(Console.OpenStandardInput(), Encoding.UTF8);
        Console.SetOut(Console.Error);
        var options = new JsonSerializerOptions { Encoder = JavaScriptEncoder.UnsafeRelaxedJsonEscaping };
        for (string line; (line = stdin.ReadLine()) != null;)
        {
            JsonObject request;
            try { request = JsonNode.Parse(line) as JsonObject; } catch (JsonException) { continue; }
            if (request?["id"] == null) continue;
            var reply = new JsonObject { ["jsonrpc"] = "2.0", ["id"] = request["id"].DeepClone() };
            try { reply["result"] = Dispatch((string)request["method"], request["params"] as JsonArray ?? new JsonArray()); }
            catch (Exception e)
            {
                var cause = e is TargetInvocationException && e.InnerException != null ? e.InnerException : e;
                reply["error"] = new JsonObject { ["code"] = -32000, ["message"] = cause.GetType().Name + ": " + cause.Message, ["data"] = new JsonObject { ["type"] = cause.GetType().FullName } };
            }
            stdout.WriteLine(reply.ToJsonString(options));
        }
    }

    static IEnumerable<MethodInfo> Exports() => typeof(AuiHost).Assembly.GetTypes().Where(t => t != typeof(AuiHost) && t.IsPublic)
        .SelectMany(t => t.GetMethods(BindingFlags.Public | BindingFlags.Static | BindingFlags.DeclaredOnly)).Where(m => !m.IsSpecialName && m.Name != "Main");

    static JsonNode Dispatch(string method, JsonArray p)
    {
        switch (method)
        {
            case "aui.hello": return new JsonObject { ["protocol"] = "1.0", ["language"] = "csharp", ["version"] = Environment.Version.ToString() };
            case "rpc.list": return new JsonArray(Exports().Select(m => m.Name).Distinct().OrderBy(n => n).Select(n => (JsonNode)n).ToArray());
            case "aui.release": refs.Remove((long)p[0]); return null;
            case "aui.call":
                var self = Ref(p[0]);
                return Invoke(self.GetType().GetMethods(BindingFlags.Public | BindingFlags.Instance).Where(m => m.DeclaringType != typeof(object)), self, (string)p[1], p.Skip(2).ToList());
            case "aui.get":
                var target = Ref(p[0]); var name = (string)p[1];
                var property = target.GetType().GetProperty(name);
                if (property != null) return Encode(property.GetValue(target), 0);
                var field = target.GetType().GetField(name) ?? throw new MissingFieldException(name);
                return Encode(field.GetValue(target), 0);
            default: return Invoke(Exports(), null, method, p.ToList());
        }
    }

    static object Ref(JsonNode id) => refs.TryGetValue((long)id, out var o) ? o : throw new ArgumentException("مرجع مجهول");

    static JsonNode Invoke(IEnumerable<MethodInfo> methods, object self, string name, List<JsonNode> args)
    {
        foreach (var m in methods.Where(m => m.Name == name && m.GetParameters().Length == args.Count))
        {
            object[] values;
            try { values = m.GetParameters().Select((x, i) => Decode(args[i], x.ParameterType)).ToArray(); }
            catch (Exception e) when (e is JsonException || e is FormatException || e is InvalidOperationException || e is OverflowException || e is NotSupportedException) { continue; }
            return Encode(m.Invoke(self, values), 0);
        }
        throw new MissingMethodException("لا دالة " + name + " تقبل هذه الوسائط");
    }

    static object Decode(JsonNode v, Type type)
    {
        var value = Untag(v);
        if (value == null) return type.IsValueType && Nullable.GetUnderlyingType(type) == null ? throw new InvalidOperationException() : null;
        if (type.IsInstanceOfType(value)) return value;
        if (value is long whole && (type == typeof(int) || type == typeof(short) || type == typeof(decimal) || type == typeof(double))) return Convert.ChangeType(whole, type);
        if (value is decimal || value is System.Numerics.BigInteger) return Convert.ChangeType(value, type);
        return JsonSerializer.SerializeToNode(value).Deserialize(type);
    }

    // يحول JSON إلى قيم CLR ويفك الوسوم في أي عمق
    static object Untag(JsonNode v)
    {
        switch (v)
        {
            case null: return null;
            case JsonArray a: return a.Select(Untag).ToList();
            case JsonObject o:
                if (o["$aui"] != null)
                {
                    var tag = (string)o["$aui"];
                    if (tag == "ref") return Ref(o["id"]);
                    if (tag == "decimal") return decimal.Parse((string)o["v"], System.Globalization.CultureInfo.InvariantCulture);
                    if (tag == "int") return System.Numerics.BigInteger.Parse((string)o["v"]) is var b && b >= long.MinValue && b <= long.MaxValue ? (object)(long)b : b;
                    if (tag == "map") return ((JsonArray)o["v"]).ToDictionary(p => (string)p[0], p => Untag(p[1]));
                }
                return o.ToDictionary(p => p.Key, p => Untag(p.Value));
            default:
                var e = v.GetValue<JsonElement>();
                return e.ValueKind == JsonValueKind.String ? e.GetString() : e.ValueKind == JsonValueKind.True ? true : e.ValueKind == JsonValueKind.False ? false
                    : e.TryGetInt64(out var i) ? i : (object)e.GetDouble();
        }
    }

    static JsonNode Encode(object v, int depth)
    {
        if (depth > 100) throw new InvalidOperationException("بنية أعمق من الحد");
        switch (v)
        {
            case null: return null;
            case bool b: return b;
            case string s: return s;
            case decimal d: return new JsonObject { ["$aui"] = "decimal", ["v"] = d.ToString(System.Globalization.CultureInfo.InvariantCulture) };
            case int i: return i;
            case long l: return l > Safe || l < -Safe ? new JsonObject { ["$aui"] = "int", ["v"] = l.ToString() } : JsonValue.Create(l);
            case double x: return x;
            case float f: return (double)f;
            case IDictionary map:
                var result = new JsonObject();
                foreach (DictionaryEntry e in map) result[e.Key.ToString()] = Encode(e.Value, depth + 1);
                if (!map.Contains("$aui")) return result;
                var pairs = new JsonArray();
                foreach (var kv in result) pairs.Add(new JsonArray(kv.Key, kv.Value?.DeepClone()));
                return new JsonObject { ["$aui"] = "map", ["v"] = pairs };
            case IEnumerable items:
                var array = new JsonArray();
                foreach (var x in items) array.Add(Encode(x, depth + 1));
                return array;
            default:
                refs[++counter] = v;
                return new JsonObject { ["$aui"] = "ref", ["id"] = counter, ["type"] = v.GetType().Name };
        }
    }
}
