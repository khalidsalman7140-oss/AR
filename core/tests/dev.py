# المنقح (DAP) وسجل الحزم وإكمال وتنسيق خادم اللغة
import os, subprocess, pathlib, tempfile, json, sys, threading, functools, http.server
root = pathlib.Path(__file__).resolve().parents[1]; arab = os.environ.get('ARAB_BIN') or str(root/'arab'); bad = n = 0
def chk(name, ok, info=''):
    global bad, n; n += 1
    if not ok: bad += 1; print('FAIL', name, info)
class Proto:
    def __init__(s, cmd, cwd):
        s.p = subprocess.Popen([arab, cmd], stdin=subprocess.PIPE, stdout=subprocess.PIPE, cwd=cwd); s.seq = 0
        s.timer = threading.Timer(40, s.p.kill); s.timer.start()
    def send(s, obj):
        b = json.dumps(obj, ensure_ascii=False).encode(); s.p.stdin.write(b'Content-Length: %d\r\n\r\n' % len(b) + b); s.p.stdin.flush()
    def read(s):
        size = 0
        while True:
            line = s.p.stdout.readline()
            if not line: raise EOFError
            if line.startswith(b'Content-Length:'): size = int(line.split(b':')[1])
            if line == b'\r\n': return json.loads(s.p.stdout.read(size))
    def req(s, command, args=None):
        s.seq += 1; s.send({'seq': s.seq, 'type': 'request', 'command': command, 'arguments': args or {}})
        while True:
            m = s.read(); s.log.append(m)
            if m.get('type') == 'response' and m['request_seq'] == s.seq: return m
    def until(s, event):
        for m in s.log:
            if m.get('event') == event and not m.get('_seen'): m['_seen'] = 1; return m
        while True:
            m = s.read(); s.log.append(m)
            if m.get('event') == event: m['_seen'] = 1; return m
with tempfile.TemporaryDirectory() as d:
    d = pathlib.Path(d)
    src = 'دالة جمع(أ, ب):\n    ن = أ + ب\n    أرجع ن\nق = [1, 2]\nس = جمع(3, 4)\nاطبع(س)\nاطبع("آخر")\n'
    (d/'ن.arab').write_text(src, encoding='utf-8')
    x = Proto('منقح', d); x.log = []
    chk('initialize', x.req('initialize')['success'])
    x.req('launch', {'program': str(d/'ن.arab')})
    r = x.req('setBreakpoints', {'source': {'path': str(d/'ن.arab')}, 'breakpoints': [{'line': 5}]}); chk('نقطة توقف', r['body']['breakpoints'][0]['verified'], r)
    x.req('configurationDone'); e = x.until('stopped'); chk('توقف', e['body']['reason'] == 'breakpoint', e)
    st = lambda: x.req('stackTrace', {'threadId': 1})['body']['stackFrames']
    chk('السطر 5', st()[0]['line'] == 5, st())
    g = {v['name']: v for v in x.req('variables', {'variablesReference': 2})['body']['variables']}; chk('العامة', g['ق']['value'] == '[1, 2]' and g['ق']['variablesReference'] > 0, g)
    items = x.req('variables', {'variablesReference': g['ق']['variablesReference']})['body']['variables']; chk('فتح القائمة', [i['value'] for i in items] == ['1', '2'], items)
    x.req('stepIn'); x.until('stopped'); f = st(); chk('دخول الدالة', f[0]['line'] == 2 and f[0]['name'] == 'جمع' and len(f) == 2, f)
    x.req('next'); x.until('stopped'); l = {v['name']: v['value'] for v in x.req('variables', {'variablesReference': 1})['body']['variables']}; chk('المحلية', l == {'أ': '3', 'ب': '4', 'ن': '7'}, l)
    chk('evaluate', x.req('evaluate', {'expression': 'ن'})['body']['result'] == '7')
    x.req('stepOut'); x.until('stopped'); chk('خروج', len(st()) == 1, st())
    x.req('continue'); x.until('terminated')
    out = ''.join(m['body']['output'] for m in x.log if m.get('event') == 'output'); chk('المخرجات', out == '7\nآخر\n', repr(out))
    chk('لا توقف مكرر', sum(m.get('event') == 'stopped' for m in x.log) == 4)
    x.req('disconnect'); chk('خروج نظيف', x.p.wait(5) == 0); x.timer.cancel()

    # خادم اللغة: تنسيق وإكمال
    x = Proto('خادم_اللغة', d)
    def rpc(method, params, i=None):
        m = {'jsonrpc': '2.0', 'method': method, 'params': params}
        if i: m['id'] = i
        x.send(m); return x.read() if i or method.endswith('didOpen') else None
    cap = rpc('initialize', {}, 1)['result']['capabilities']; chk('قدرات', cap['documentFormattingProvider'])
    rpc('textDocument/didOpen', {'textDocument': {'uri': 'file:///a.arab', 'text': 'دالة حساب_خاص():\n  أرجع 1\n'}})
    f = rpc('textDocument/formatting', {'textDocument': {'uri': 'file:///a.arab'}}, 2)['result']; chk('تنسيق', f and f[0]['newText'] == 'دالة حساب_خاص():\n    أرجع 1\n', f)
    c = [i['label'] for i in rpc('textDocument/completion', {'textDocument': {'uri': 'file:///a.arab'}}, 3)['result']]; chk('إكمال', 'حساب_خاص' in c and 'دالة' in c)
    x.p.kill(); x.timer.cancel()

    # سجل حزم عن بعد عبر HTTP حقيقي
    reg = d/'registry'; lib = d/'lib'; app = d/'app'
    for p in (reg, lib, app): p.mkdir()
    def sh(cwd, *a): return subprocess.run([arab, *a], cwd=cwd, capture_output=True, text=True, timeout=40, stdin=subprocess.DEVNULL)
    (lib/'حزمة.json').write_text('{"اسم": "حساب", "إصدار": "1.2.0", "تبعيات": {}}', encoding='utf-8')
    (lib/'حساب.arab').write_text('دالة ضعف(س):\n    أرجع س * 2\n', encoding='utf-8')
    chk('نشر', sh(lib, 'حزم', 'انشر', '../registry').returncode == 0)
    chk('الإصدار لا يتغير', sh(lib, 'حزم', 'انشر', '../registry').returncode != 0)
    class Quiet(http.server.SimpleHTTPRequestHandler):
        def log_message(s, *a): pass
    srv = http.server.ThreadingHTTPServer(('127.0.0.1', 0), functools.partial(Quiet, directory=str(reg))); threading.Thread(target=srv.serve_forever, daemon=True).start()
    (app/'حزمة.json').write_text(json.dumps({'اسم': 'ت', 'سجل': f'http://127.0.0.1:{srv.server_port}', 'تبعيات': {}}, ensure_ascii=False), encoding='utf-8')
    r = sh(app, 'حزم', 'أضف', 'حساب@1.2.0'); chk('تثبيت من السجل', r.returncode == 0, r.stderr + r.stdout)
    (app/'م.arab').write_text('استورد حساب\nاطبع(حساب.ضعف(21))\n', encoding='utf-8'); r = sh(app, 'شغل', 'م.arab'); chk('استعمال', r.stdout == '42\n', r.stderr)
    chk('تحقق', sh(app, 'حزم', 'تحقق').returncode == 0)
    # عبث في السجل بعد القفل
    f = reg/'حساب'/'1.2.0.json'; original = f.read_text(encoding='utf-8'); f.write_text(original.replace('* 2', '* 3'), encoding='utf-8')
    chk('القفل يكشف العبث في السجل', sh(app, 'حزم', 'ثبت').returncode != 0)
    evil = json.loads(original); evil['ملفات'] = {'../../x.arab': '1'}; f.write_text(json.dumps(evil), encoding='utf-8')
    r = sh(app, 'حزم', 'حدث'); chk('يرفض مسارات خارج الحزمة', r.returncode != 0 and not (d/'x.arab').exists(), r.stderr)
    (app/'حزمة.json').write_text('{"سجل": "http://example.com", "تبعيات": {"حساب": "1.2.0"}}', encoding='utf-8')
    chk('يرفض سجلاً غير مشفر', 'https' in sh(app, 'حزم', 'حدث').stderr)
    srv.shutdown()
print(f'{n} اختبار أدوات، {bad} فاشل'); sys.exit(1 if bad else 0)
