# اختبارات أمنية: مصفوفة العزل على السجل الفعلي، وعامل خبيث، وبوابة قبل المصادقة
import os, subprocess, pathlib, tempfile, json, sys, socket, time
root = pathlib.Path(__file__).resolve().parents[1]; arab = os.environ.get('ARAB_BIN') or str(root/'arab'); bad = n = 0
def chk(name, ok, info=''):
    global bad, n; n += 1
    if not ok: bad += 1; print('FAIL', name, str(info)[:500])
d = pathlib.Path(tempfile.mkdtemp())
def run(src, *flags, **kw):
    (d/'t.arab').write_text(src, encoding='utf-8')
    return subprocess.run([arab, *flags, 'شغل', 't.arab'], cwd=d, capture_output=True, text=True, errors='replace', timeout=60, stdin=subprocess.DEVNULL, **kw)
# ١) كل وحدة حساسة مرفوضة في الوضع المعزول
for module in ['الملفات', 'الشبكات', 'قواعد_البيانات', 'توازي', 'جسر']:
    r = run(f'استورد {module}\n', '--معزول'); chk(f'العزل يمنع {module}', r.returncode == 1 and 'صلاحية' in r.stderr, r.stderr)
for call in ['اتصل("127.0.0.1", 80)', 'استمع(8999)', 'اخدم(8999, دالة(ط): ط)']:
    r = run(f'استورد أحداث\nأحداث.{call}\n', '--معزول'); chk('العزل يمنع أحداث.' + call, r.returncode == 1 and 'صلاحية' in r.stderr, r.stderr)
r = run('استورد أحداث\nانتظر أحداث.نم(0.01)\nاطبع("ok")\n', '--معزول'); chk('المؤقت مسموح معزولاً', r.stdout == 'ok\n', r.stderr)
# ٢) لا يلتف على العزل باستيراد وحدة محلية
(d/'وسيط.arab').write_text('استورد الملفات\nالملفات.اكتب("escape", "1")\n', encoding='utf-8')
r = run('استورد وسيط\n', '--معزول'); chk('الوحدة المستوردة معزولة أيضاً', r.returncode == 1 and not (d/'escape').exists(), r.stderr)
r = run('استورد الملفات\n', '--معزول', '--اسمح=شبكة'); chk('الإذن لا يتعدى صنفه', r.returncode == 1 and 'صلاحية' in r.stderr, r.stderr)
# ٣) حدود الموارد
r = run('ق = []\nطالما صحيح:\n    ق.أضف("x" * 1000000)\n', env={**os.environ, 'ARAB_MAX_MB': '64'}); chk('حد الذاكرة', r.returncode == 1 and ('ذاكرة' in r.stderr or 'الحد' in r.stderr), r.stderr)
r = run('طالما صحيح:\n    س = 1\n', '--مهلة=1'); chk('حد الزمن', r.returncode == 1 and 'مهلة' in r.stderr, r.stderr)
# ٤) عامل خبيث: ردود مشوهة يجب أن تعطي أخطاء لا انهياراً
evil = r'''import sys, json
payloads = {"ref": {"$aui": "ref"}, "map": {"$aui": "map", "v": [1]}, "dec": {"$aui": "decimal", "v": "abc"}, "int": {"$aui": "int", "v": "9" * 400},
            "deep": None, "huge": "x" * 100, "badid": None, "noise": None, "trunc": None}
for line in sys.stdin:
    r = json.loads(line); m = r["method"]; i = r["id"]
    if m == "aui.hello": print(json.dumps({"id": i, "result": {"protocol": "1.0", "language": "evil"}}), flush=True); continue
    if m == "deep": print('{"id": %d, "result": ' % i + "[" * 100000 + "]" * 100000 + "}", flush=True); print(json.dumps({"id": i, "result": "after"}), flush=True); continue
    if m == "badid": print(json.dumps({"id": "x", "result": 1}), flush=True); print(json.dumps({"id": i, "result": "ok"}), flush=True); continue
    if m == "noise": print("{not json", flush=True); print("سجل عادي", flush=True); print(json.dumps({"id": i, "result": "ok"}), flush=True); continue
    if m == "trunc": sys.stdout.write('{"id": %d, "result": "' % i); sys.stdout.flush(); sys.exit(0)
    print(json.dumps({"id": i, "result": payloads[m]}), flush=True)
'''
(d/'evil.py').write_text(evil, encoding='utf-8')
for m, want in [('ref', 'ERR'), ('map', 'ERR'), ('dec', 'ERR'), ('int', 'نص'), ('deep', 'after'), ('badid', 'ok'), ('noise', 'ok'), ('trunc', 'ERR')]:
    r = run(f'استورد جسر\nج = جسر.عملية(["{sys.executable}", "-u", "evil.py"])\nج.مهلة(10)\nحاول:\n    ر = ج.استدع("{m}")\n    اطبع(نوع(ر) == "نص" و طول(ر) > 100 أو ر == "ok" أو ر == "after", ر == "ok" أو ر == "after")\nالتقط خ:\n    اطبع("ERR")\n')
    out = r.stdout.strip()
    ok = r.returncode == 0 and (out == 'ERR' if want == 'ERR' else out.startswith('True'))
    chk('عامل خبيث: ' + m, ok, (r.returncode, r.stdout[-200:], r.stderr[-200:]))
# ٥) البوابة قبل المصادقة
s = socket.socket(); s.bind(('127.0.0.1', 0)); port = s.getsockname()[1]; s.close()
g = subprocess.Popen([arab, 'جسر-خادم', str(port), '--', sys.executable, '-c', 'import time; time.sleep(30)'], env={**os.environ, 'ARAB_TOKEN': 'x' * 32}, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True); g.stdout.readline()
c = socket.create_connection(('127.0.0.1', port), 5); sent = 0
try:
    while sent < 4_000_000: c.sendall(b'a' * 65536); sent += 65536
except OSError: pass
chk('البوابة تقطع السطر الضخم قبل المصادقة', sent < 4_000_000, sent)
c2 = socket.create_connection(('127.0.0.1', port), 5); c2.sendall(b'{"jsonrpc":"2.0","id":1,"method":"aui.hello","params":[{"token":"wrong"}]}\n'); got = c2.recv(300)
chk('رمز خاطئ يُرفض', b'unauthorized' in got, got); chk('البوابة ما زالت تعمل', g.poll() is None); g.kill()
print(f'{n} اختبار أمان، {bad} فاشل'); sys.exit(1 if bad else 0)
