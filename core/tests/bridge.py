# الجسر والمشغل وMCP والأمان وHTTP الكامل — بعمال حقيقيين
import os, subprocess, pathlib, tempfile, json, sys, shutil, hashlib, socket, time, threading, http.server
root = pathlib.Path(__file__).resolve().parents[1]; arab = os.environ.get('ARAB_BIN') or str(root/'arab'); bad = n = 0
WINE = 'winarab' in arab and not os.environ.get('ARAB_PYTHON')  # تحت Wine يلزم Python وNode الخاصان بـ Windows
PY = os.environ.get('ARAB_PYTHON', 'python3'); NODE = os.environ.get('ARAB_NODE', 'node')
def chk(name, ok, info=''):
    global bad, n; n += 1
    if os.environ.get('TRACE'): print('..', name, flush=True)
    if os.environ.get('TRACE'): print('..', name, flush=True)
    if not ok: bad += 1; print('FAIL', name, str(info)[:700])
def port():
    s = socket.socket(); s.bind(('127.0.0.1', 0)); p = s.getsockname()[1]; s.close(); return p
with tempfile.TemporaryDirectory() as tmp:
    d = pathlib.Path(tmp)
    def write(name, text): (d/name).write_text(text, encoding='utf-8')
    def sh(*a, **kw):
        kw.setdefault('stdin', subprocess.DEVNULL) if 'input' not in kw else None
        return subprocess.run([arab, *a], cwd=d, capture_output=True, text=True, timeout=90, **kw)
    def program(src):
        write('p.arab', src); return sh('شغل', 'p.arab')
    write('عامل_عرب.arab', 'استورد عامل\nدالة جمع(أ, ب):\n    أرجع أ + ب\nدالة تحية(اسم):\n    أرجع م"أهلا {اسم}"\nدالة انفجار():\n    ارم "عطل مقصود"\nعامل.اخدم({"جمع": جمع, "تحية": تحية, "انفجار": انفجار})\n')
    self_cmd = json.dumps([arab, 'شغل', 'عامل_عرب.arab'], ensure_ascii=False)
    if 'winarab' in arab: self_cmd = json.dumps(['Z:\\tmp\\win\\arab.exe', 'شغل', 'عامل_عرب.arab'], ensure_ascii=False)
    r = program(f'استورد جسر\nع = جسر.عملية({self_cmd})\nاطبع(ع.استدع("جمع", 2, 3), ع.استدع("تحية", "ليلى"))\nحاول:\n    ع.استدع("انفجار")\nالتقط خ:\n    اطبع("عطل مقصود" في خ)\nحاول:\n    ع.استدع("لا_شيء")\nالتقط خ:\n    اطبع("غير موجودة" في خ)\nاطبع(ع.استدع("جمع", [1], [2]))\nع.أغلق()\nحاول:\n    ع.استدع("جمع", 1, 1)\nالتقط خ:\n    اطبع("مغلق" في خ)\n')
    chk('عامل بلغة عرب', r.stdout == '5 أهلا ليلى\nTrue\nTrue\n[1, 2]\nTrue\n', r.stdout + r.stderr)
    if not WINE:
        r = sh('توافق', 'Z:\\tmp\\win\\arab.exe' if 'winarab' in arab else arab, 'شغل', 'عامل_عرب.arab'); chk('توافق AUI لعامل عرب', r.returncode == 0 and '6 ناجحة' in r.stdout, r.stdout)
        write('أدوات.py', 'def مجموع(a):\n    print("سجل لا يفسد البروتوكول")\n    return sum(a)\ndef info():\n    return {"n": None, "b": True, "ع": "نص"}\ndef boom():\n    1/0\ndef slow():\n    import time; time.sleep(5)\ndef die():\n    import os; os._exit(3)\n_سر = 1\n')
        r = program('استورد جسر\nر = جسر.بايثون("math")\nاطبع(ر.استدع("sqrt", 16), ر.استدع("factorial", 5))\nب = جسر.بايثون("./أدوات.py")\nاطبع(ب.استدع("مجموع", [1, 2, 3]), ب.استدع("info"))\nحاول:\n    ب.استدع("boom")\nالتقط خ:\n    اطبع("ZeroDivisionError" في خ)\nحاول:\n    ب.استدع("__class__")\nالتقط خ:\n    اطبع("مرفوض")\nب.مهلة(0.5)\nحاول:\n    ب.استدع("slow")\nالتقط خ:\n    اطبع("مهلة" في خ)\nج = جسر.بايثون("./أدوات.py")\nحاول:\n    ج.استدع("die")\nالتقط خ:\n    اطبع("توقف العامل" في خ)\n')
        chk('بايثون', r.stdout == "4.0 120\n6 {'n': فارغ, 'b': True, 'ع': 'نص'}\nTrue\nمرفوض\nTrue\nTrue\n", r.stdout + r.stderr)
        write('tool.js', 'exports.double = x => x * 2;\nexports.later = async s => { await new Promise(r => setTimeout(r, 20)); console.log("log"); return s.toUpperCase(); };\n')
        r = program('استورد جسر\nج = جسر.جافاسكريبت("./tool.js")\nاطبع(ج.استدع("double", 21), ج.استدع("later", "abc"))\nم = جسر.جافاسكريبت("path")\nاطبع(م.استدع("basename", "/a/b.txt"))\nحاول:\n    ج.استدع("constructor")\nالتقط خ:\n    اطبع("مرفوض")\n')
        chk('جافاسكريبت', r.stdout == '42 ABC\nb.txt\nمرفوض\n', r.stdout + r.stderr)
        r = sh('توافق', PY, '-u', str(root/'lib/جسر/python/host.py'), 'math'); chk('توافق مضيف بايثون', r.returncode == 0, r.stdout)
    r = program('استورد جسر\nجسر.عملية(["برنامج_غير_موجود_abc"])\n'); chk('برنامج مفقود', r.returncode == 1 and 'تعذر تشغيل' in r.stderr, r.stderr)
    write('p.arab', 'استورد جسر\n'); r = sh('--معزول', 'شغل', 'p.arab'); chk('العزل يمنع الجسر', r.returncode == 1 and 'صلاحية' in r.stderr, r.stderr)
    # ---- أمان: يطابق مكتبة مستقلة ----
    r = program('استورد أمان\nاطبع(أمان.بصمة("abc"))\nح = أمان.خلط_كلمة_السر("سر طويل جدا")\nاطبع(ح)\nاطبع(أمان.تحقق_كلمة_السر("سر طويل جدا", ح), أمان.تحقق_كلمة_السر("خطأ", ح), طول(أمان.رمز_عشوائي()), أمان.رمز_عشوائي() != أمان.رمز_عشوائي())\n')
    lines = r.stdout.split('\n'); chk('SHA-256', lines[0] == hashlib.sha256(b'abc').hexdigest(), r.stdout + r.stderr)
    _, it, salt, h = lines[1].split('$'); chk('PBKDF2 يطابق hashlib', hashlib.pbkdf2_hmac('sha256', 'سر طويل جدا'.encode(), salt.encode(), int(it)).hex() == h, lines[1])
    chk('تحقق كلمة السر', lines[2] == 'True False 64 True', lines[2])
    # ---- طلب HTTP كامل ----
    class H(http.server.BaseHTTPRequestHandler):
        def log_message(s, *a): pass
        def do_POST(s):
            body = s.rfile.read(int(s.headers['Content-Length']))
            out = json.dumps({'got': json.loads(body), 'auth': s.headers['Authorization'], 'type': s.headers['Content-Type']}, ensure_ascii=False).encode()
            s.send_response(201 if s.headers['Authorization'] else 401); s.send_header('X-Test', 'yes'); s.send_header('Content-Length', str(len(out))); s.end_headers(); s.wfile.write(out)
    srv = http.server.ThreadingHTTPServer(('127.0.0.1', 0), H); threading.Thread(target=srv.serve_forever, daemon=True).start()
    r = program(f'استورد الشبكات باسم ش\nاستورد جيسون\nر = ش.طلب("POST", "http://127.0.0.1:{srv.server_port}/x", {{"ا": 1}}, {{"Authorization": "Bearer t"}})\nاطبع(ر["رمز"], ر["ترويسات"]["x-test"], جيسون.حلل(ر["جسم"]))\n')
    chk('POST بترويسات', r.stdout == "201 yes {'got': {'ا': 1}, 'auth': 'Bearer t', 'type': 'application/json'}\n", r.stdout + r.stderr)
    r = program(f'استورد الشبكات باسم ش\nش.طلب("GET", "http://127.0.0.1:1/", فارغ, {{"a": "b\\r\\nX: 1"}})\n'); chk('منع حقن الترويسات', r.returncode == 1 and 'ترويسة' in r.stderr, r.stderr)
    srv.shutdown()
    # ---- مشغل المنظومة: عرب + بايثون + جافاسكريبت ----
    if not WINE:
        a, b, c = port(), port(), port()
        write('api.arab', f'استورد أحداث\nدالة عالج(ط):\n    أرجع "arab"\nانتظر أحداث.اخدم({a}, عالج)\n')
        write('web.py', f'import http.server\nclass H(http.server.BaseHTTPRequestHandler):\n    def do_GET(s): s.send_response(200); s.send_header("Content-Length","2"); s.end_headers(); s.wfile.write(b"py")\nhttp.server.HTTPServer(("127.0.0.1",{b}),H).serve_forever()\n')
        write('node.js', f'require("http").createServer((q,r)=>r.end("js")).listen({c},"127.0.0.1");\n')
        write('flaky.py', 'import pathlib, time, sys\np = pathlib.Path("tries")\nk = int(p.read_text()) if p.exists() else 0\np.write_text(str(k+1))\nif k < 2: sys.exit(5)\ntime.sleep(30)\n')
        spec = {'خدمات': {'واجهة': {'أمر': ['node', 'node.js'], 'يعتمد_على': ['خلفية'], 'صحة': f'http://127.0.0.1:{c}/'},
                          'خلفية': {'أمر': ['python3', 'web.py'], 'يعتمد_على': ['أساس'], 'صحة': f'http://127.0.0.1:{b}/'},
                          'أساس': {'أمر': ['arab', 'شغل', 'api.arab'], 'صحة': f'http://127.0.0.1:{a}/'},
                          'تهيئة': {'أمر': ['python3', '-c', 'open("ready","w").write("1")'], 'مرة': True},
                          'هشة': {'أمر': ['python3', 'flaky.py'], 'إعادة': 3}}}
        write('system.json', json.dumps(spec, ensure_ascii=False))
        r = sh('منظومة', 'system.json', '--مدة=3')
        o = r.stdout; chk('المنظومة', r.returncode == 0 and o.index('سليمة: أساس') < o.index('بدأت: خلفية') < o.index('بدأت: واجهة') and 'أُوقفت' in o, o + r.stderr)
        chk('إعادة التشغيل', o.count('تعطلت هشة') == 2 and (d/'tries').read_text() == '3', o)
        chk('مهمة لمرة', (d/'ready').exists() and 'اكتملت: تهيئة' in o, o)
        time.sleep(0.3); closed = 0
        for p in (a, b, c):
            try: socket.create_connection(('127.0.0.1', p), 1).close()
            except OSError: closed += 1
        chk('لا عمليات يتيمة', closed == 3, closed)
        for name, bad_spec, want in [('دائري', {'خدمات': {'a': {'أمر': ['true'], 'يعتمد_على': ['b']}, 'b': {'أمر': ['true'], 'يعتمد_على': ['a']}}}, 'دائري'),
                                     ('تعطل دائم', {'خدمات': {'a': {'أمر': ['python3', '-c', 'raise SystemExit(7)'], 'إعادة': 1}}}, 'تعطلت 2'),
                                     ('مجهولة', {'خدمات': {'a': {'أمر': ['true'], 'يعتمد_على': ['z']}}}, 'غير معرّفة')]:
            write('bad.json', json.dumps(bad_spec, ensure_ascii=False)); r = sh('منظومة', 'bad.json', '--مدة=5'); chk('رفض ' + name, r.returncode == 1 and want in r.stderr, r.stdout + r.stderr)
    # ---- MCP ----
    def mcp(msgs):
        r = subprocess.run([arab, 'mcp'], cwd=d, input=''.join(json.dumps(m, ensure_ascii=False) + '\n' for m in msgs), capture_output=True, text=True, timeout=90)
        return {x['id']: x for x in map(json.loads, r.stdout.splitlines())}
    call = lambda i, name, args: {'jsonrpc': '2.0', 'id': i, 'method': 'tools/call', 'params': {'name': name, 'arguments': args}}
    spec = 'مشروع م\nكيان أ:\n    ب: نص، مطلوب\n'
    o = mcp([{'jsonrpc': '2.0', 'id': 1, 'method': 'initialize', 'params': {}}, {'jsonrpc': '2.0', 'method': 'notifications/initialized'}, {'jsonrpc': '2.0', 'id': 2, 'method': 'tools/list'},
             call(3, 'arab_check', {'code': 'س = "أ" - 1'}), call(4, 'arab_run', {'code': 'اطبع(6 * 7)'}), call(5, 'arab_run', {'code': 'استورد الملفات\nالملفات.اكتب("hack", "1")'}),
             call(6, 'arab_run', {'code': 'طالما صحيح:\n    س = 1'}), call(7, 'arab_build_project', {'spec': spec, 'folder': 'proj'}), call(8, 'arab_build_project', {'spec': spec, 'folder': '../out'}),
             {'jsonrpc': '2.0', 'id': 9, 'method': 'server/discover'}, call(10, 'nope', {}), {'jsonrpc': '2.0', 'id': 11, 'method': 'x/y'}])
    text = lambda i: o[i]['result']['content'][0]['text']
    chk('MCP قائمة', [t['name'] for t in o[2]['result']['tools']] == ['arab_check', 'arab_run', 'arab_build_project', 'arab_reference'] and o[1]['result']['protocolVersion'], o[2])
    chk('MCP فحص', 'غير صالحة' in text(3) and o[3]['result']['isError'], o[3])
    chk('MCP تشغيل', text(4) == '42\n' and not o[4]['result']['isError'], o[4])
    chk('MCP معزول', o[5]['result']['isError'] and not (d/'hack').exists(), o[5])
    chk('MCP مهلة', o[6]['result']['isError'], o[6])
    chk('MCP بناء', (d/'proj/رئيسي.arab').exists() and not o[7]['result']['isError'], o[7])
    chk('MCP يمنع الخروج من المجلد', o[8]['result']['isError'] and not (d.parent/'out').exists(), o[8])
    chk('MCP 2026', '2026-07-28' in o[9]['result']['supportedVersions'] and o[10]['error']['code'] == -32602 and o[11]['error']['code'] == -32601, (o[9], o[10]))
print(f'{n} اختبار جسر ومنظومة، {bad} فاشل')

# مثال المنظومة كاملاً: ثلاث لغات وطلب يمر عبرها
if not WINE:
    import urllib.request as u
    with tempfile.TemporaryDirectory() as tmp:
        d = pathlib.Path(tmp)/'m'; shutil.copytree(root/'apps/منظومة', d)
        p = subprocess.Popen([arab, 'منظومة', 'منظومة.json', '--مدة=8'], cwd=d, stdout=subprocess.PIPE, text=True)
        lines = []
        while len([x for x in lines if x.startswith('سليمة')]) < 3 and (x := p.stdout.readline()): lines.append(x)
        post = lambda amount: json.load(u.urlopen(u.Request('http://127.0.0.1:8700/', data=json.dumps({'العميل': 'سارة', 'المبلغ': amount, 'الدخل': 1000}, ensure_ascii=False).encode(), method='POST'), timeout=10))
        results = [post(5000), post(50000)]
        sent = json.load(u.urlopen('http://127.0.0.1:8702/sent', timeout=5))
        code = p.wait(30)
        ok = results == [{'مقبول': True}, {'مقبول': False}] and [x['مقبول'] for x in sent] == [True, False] and code == 0
        print('مثال المنظومة بثلاث لغات:', 'نجح' if ok else f'فشل {lines} {results} {sent}'); sys.exit(0 if ok and not bad else 1)
