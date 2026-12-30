<?php
// مضيف AUI 1.0 لـ PHP: الدوال المعرّفة في ملفك، وتُعاد الكائنات مراجعَ
$out = fopen('php://stdout', 'w');
ob_start(function ($text) { fwrite(STDERR, $text); return ''; }, 1);  // echo في شيفرتك لا يفسد البروتوكول
$before = get_defined_functions()['user'];
require $argv[1][0] === '/' || preg_match('/^[A-Za-z]:/', $argv[1]) ? $argv[1] : getcwd() . '/' . $argv[1];
$exports = array_values(array_diff(get_defined_functions()['user'], $before));
$refs = []; $counter = 0;

function decode($v) {
    global $refs;
    if (!is_array($v)) return $v;
    switch ($v['$aui'] ?? null) {
        case 'int': return (string)(int)$v['v'] === $v['v'] ? (int)$v['v'] : $v['v'];
        case 'decimal': return $v['v'];
        case 'ref': if (!isset($refs[$v['id']])) throw new InvalidArgumentException('مرجع مجهول'); return $refs[$v['id']];
        case 'map': $m = []; foreach ($v['v'] as [$k, $x]) $m[$k] = decode($x); return $m;
    }
    return array_map('decode', $v);
}
function encode($v, $depth = 0) {
    global $refs, $counter;
    if ($depth > 100) throw new RuntimeException('بنية أعمق من الحد');
    if (is_int($v) && ($v > 9007199254740992 || $v < -9007199254740992)) return ['$aui' => 'int', 'v' => (string)$v];
    if (is_object($v)) { $refs[++$counter] = $v; return ['$aui' => 'ref', 'id' => $counter, 'type' => get_class($v)]; }
    if (!is_array($v)) return $v;
    $r = []; foreach ($v as $k => $x) $r[$k] = encode($x, $depth + 1);
    if (array_is_list($r)) return $r;
    if (array_key_exists('$aui', $r)) { $pairs = []; foreach ($r as $k => $x) $pairs[] = [(string)$k, $x]; return ['$aui' => 'map', 'v' => $pairs]; }
    return (object)$r;
}
function dispatch($method, $params) {
    global $exports, $refs;
    switch ($method) {
        case 'aui.hello': return ['protocol' => '1.0', 'language' => 'php', 'version' => PHP_VERSION];
        case 'rpc.list': return $exports;
        case 'aui.release': unset($refs[$params[0]]); return null;
        case 'aui.call': case 'aui.get':
            if (!isset($refs[$params[0]])) throw new InvalidArgumentException('مرجع مجهول');
            $o = $refs[$params[0]]; $name = $params[1];
            if ($method === 'aui.get') { $public = get_object_vars($o); if (!array_key_exists($name, $public)) throw new InvalidArgumentException("لا حقل $name"); return encode($public[$name]); }
            if (str_starts_with($name, '__') || !is_callable([$o, $name])) throw new BadMethodCallException("لا دالة $name");
            return encode($o->$name(...decode(array_slice($params, 2))));
    }
    if (!in_array(strtolower($method), $exports, true)) throw new BadFunctionCallException("دالة غير موجودة: $method");
    return encode($method(...decode($params)));
}
$flags = JSON_UNESCAPED_UNICODE | JSON_UNESCAPED_SLASHES | JSON_PRESERVE_ZERO_FRACTION;
while (($line = fgets(STDIN)) !== false) {
    $request = json_decode($line, true, 512, JSON_BIGINT_AS_STRING);
    if (!is_array($request) || !isset($request['id'], $request['method'])) continue;
    try {
        $reply = json_encode(['jsonrpc' => '2.0', 'id' => $request['id'], 'result' => dispatch($request['method'], $request['params'] ?? [])], $flags | JSON_THROW_ON_ERROR);
    } catch (Throwable $e) {
        $reply = json_encode(['jsonrpc' => '2.0', 'id' => $request['id'], 'error' => ['code' => -32000, 'message' => get_class($e) . ': ' . $e->getMessage(), 'data' => ['type' => get_class($e)]]], $flags);
    }
    fwrite($out, $reply . "\n");
}
