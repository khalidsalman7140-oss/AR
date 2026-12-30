# مشغل الاختبارات (Python للاختبار فقط؛ المحرك لا يحتاجه)
import os, subprocess, pathlib, sys, tempfile, json
root = pathlib.Path(__file__).resolve().parents[1]; arab = os.environ.get('ARAB_BIN') or str(root/'arab'); bad = total = 0
def check(name, ok, info=''):
    global bad, total; total += 1
    if not ok: bad += 1; print('FAIL', name, info)
def run(src, *extra):
    with tempfile.TemporaryDirectory() as d:
        p = pathlib.Path(d)/'t.arab'; p.write_text(src, encoding='utf-8')
        return subprocess.run([arab, 'شغل', str(p), *extra], capture_output=True, text=True, timeout=30, cwd=d, stdin=subprocess.DEVNULL)
for f in sorted((root/'tests/cases').glob('*.arab')):
    r = run(f.read_text(encoding='utf-8'))
    check(f.stem, r.returncode == 0 and r.stdout == f.with_suffix('.out').read_text(encoding='utf-8'), r.stdout + r.stderr)
# كل خطأ يجب أن يعطي رسالة وخروجاً بـ1 دون انهيار
errors = {
 'اسم مجهول': ('اطبع(س)', 'غير معرّف'), 'ثابت': ('ثابت س = 1\nس = 2', 'الثابت'),
 'خارجي ناقص': ('س = 0\nدالة ف():\n    س += 1\n', 'خارجي'), 'نوع ساكن': ('اجعل س: عدد = "أ"', 'أنواع'),
 'فيض': ('اطبع(9223372036854775807 + 1)', 'تجاوز'), 'فيض مبلغ': ('م = مبلغ("999999999999999999")\nاطبع(م*م*م)', 'تجاوز'),
 'خلط مبلغ': ('مبلغ("1") + 0.5', 'المبالغ'), 'مفتاح': ('د = {[1]: 2}', 'مفتاح'),
 'تداخل': ('س = ' + '('*5000 + '1' + ')'*5000, 'الحد'), 'اتجاه خفي': ('س = 1 \u202e', 'اتجاه'),
 'فهرس': ('[1][5]', 'فهرس'), 'صفر': ('1 % 0', 'صفر'), 'إزاحة': ('إذا صحيح:\n        اطبع(1)\n    اطبع(2)', 'إزاحة'),
 'أرجع خارج': ('أرجع 1', 'خارج'), 'ذاكرة': ('س = "a" * 100000000000', 'الحد'),
}
for name, (src, want) in errors.items():
    r = run(src); check(name, r.returncode == 1 and want in r.stderr, f'{r.returncode} {r.stderr[:200]}')
with tempfile.TemporaryDirectory() as d:
    d = pathlib.Path(d)
    (d/'وحدة.arab').write_text('دالة حي():\n    أرجع "من الوحدة"\n', encoding='utf-8')
    (d/'م.arab').write_text('من وحدة استورد حي\nاطبع(حي(), وسائط_البرنامج())\n', encoding='utf-8')
    out = d/'out'; out.mkdir()
    b = subprocess.run([arab, 'ابن', str(d/'م.arab'), str(out/'app')], capture_output=True, text=True)
    (d/'وحدة.arab').unlink(); (d/'م.arab').unlink()
    runner = os.environ.get('ARAB_BIN')
    cmd = [runner.replace('winarab', 'winrun'), str(out/'app.exe')] if runner and 'winarab' in runner else [str(out/'app')]
    r = subprocess.run(cmd + ['أ'], capture_output=True, text=True, cwd=out, stdin=subprocess.DEVNULL)
    check('بناء مستقل', b.returncode == 0 and r.stdout == "من الوحدة ['أ']\n", b.stderr + r.stdout + r.stderr)
    (d/'اختبار_x.arab').write_text('تأكد(1 == 2)\n', encoding='utf-8')
    r = subprocess.run([arab, 'اختبر', str(d)], capture_output=True, text=True); check('مشغل الاختبارات يكشف الفشل', r.returncode == 1)
    r = subprocess.run([arab, 'افحص', '-'], input='اطبع(مجهول)\n', capture_output=True, text=True)
    check('فحص', json.loads(r.stdout)['تحذيرات'][0]['سطر'] == 1, r.stdout)
print(f"{total} اختبار، {bad} فاشل")

# ---- alpha.2: الأنواع، التوازي، العزل، الحزم، المنسق، خادم اللغة ----
bad2 = 0; count = 0
def chk(name, ok, info=''):
    global bad2, count; count += 1
    if not ok: bad2 += 1; print('FAIL', name, info)
def sh(*a, cwd=None, stdin=None):
    return subprocess.run([arab, *a], capture_output=True, text=True, timeout=60, cwd=cwd, input=stdin or '')
def diags(src):
    return json.loads(sh('افحص', '-', stdin=src).stdout)['أخطاء']
for src, line in [('س = "أ" - 1', 1), ('مبلغ("1") + 0.5', 1), ('دالة ف(أ):\n    أرجع أ\nف(1, 2)', 3),
                  ('دالة ف() -> نص:\n    أرجع 5', 2), ('صنف أ:\n    دالة م(ذات):\n        أرجع 1\nأ().غير_موجودة()', 4),
                  ('دالة ف(س: عدد):\n    أرجع س\nف("1")', 3), ('اجعل س: نص = "أ"\nس = 3', 2), ('صنف أ:\n    دالة بناء(ذات, ن):\n        ذات.ن = ن\nأ()', 4)]:
    d = diags(src); chk('فاحص ' + src, len(d) == 1 and d[0]['سطر'] == line, d)
for src in ['س = 1\nس = "أ"\nاطبع(س + "ب")', 'دالة ف(س: عدد؟ = فارغ):\n    أرجع س\nف(فارغ)\nف(2)',
            'صنف ا:\n    دالة م(ذات):\n        أرجع 1\nصنف ب يرث ا:\n    دالة ن(ذات):\n        أرجع ذات.م()\nب().ن()', 'اطبع(مبلغ("1") * 2 > 1)']:
    chk('لا إنذار كاذب ' + src, diags(src) == [], diags(src))

# مكالمات عكسية فاشلة كثيرة لا تستنزف العدادات (عيب alpha.1)
r = run('دالة س(x):\n    أرجع 1 // 0\nن = 0\nلكل i في مدى(1000):\n    حاول:\n        [1].حول(س)\n    التقط خ:\n        ن += 1\nاطبع(ن)\n')
chk('تعافي الاستدعاءات العكسية', r.stdout == '1000\n', r.stderr)
r = run('لكل i في مدى(10, 0, -3):\n    اطبع(i)\nلكل i في مدى(1000000000000):\n    إذا i == 2:\n        توقف\nاطبع([1,2,3,4].شريحة(1, -1), "عربية".شريحة(-3))\n')
chk('مدى كسول وشرائح', r.stdout == '10\n7\n4\n1\n[2, 3] بية\n', r.stdout + r.stderr)

with tempfile.TemporaryDirectory() as d:
    d = pathlib.Path(d)
    (d/'عمل.arab').write_text('دالة مربع(س):\n    أرجع س * س\nدالة فشل():\n    أرجع 1 // 0\nدالة عامل(دخل, خرج):\n    طالما صحيح:\n        س = دخل.استقبل()\n        إذا س == فارغ:\n            توقف\n        خرج.أرسل(س * 2)\n', encoding='utf-8')
    def par(src):
        (d/'م.arab').write_text('استورد توازي باسم ت\nاستورد عمل\n' + src, encoding='utf-8'); return sh('شغل', str(d/'م.arab'))
    r = par('م = []\nلكل i في مدى(20):\n    م.أضف(ت.شغل(عمل.مربع, i))\nن = 0\nلكل x في م:\n    ن += x.انتظر()\nاطبع(ن)\n'); chk('20 مهمة', r.stdout == '2470\n', r.stderr)
    r = par('د = ت.قناة(1)\nخ = ت.قناة(1000)\nع = [ت.شغل(عمل.عامل, د, خ), ت.شغل(عمل.عامل, د, خ)]\nلكل i في مدى(500):\n    د.أرسل(i)\nد.أغلق()\nن = 0\nلكل i في مدى(500):\n    ن += خ.استقبل()\nاطبع(ن)\n'); chk('قنوات', r.stdout == '249500\n', r.stderr)
    r = par('حاول:\n    ت.شغل(عمل.فشل).انتظر()\nالتقط خ:\n    اطبع("فشلت المهمة" في خ)\n'); chk('خطأ المهمة ينتقل', r.stdout == 'True\n', r.stderr)
    r = par('د = ت.قناة()\nت.شغل(عمل.عامل, د, ت.قناة()).انتظر()\n'); chk('كشف الجمود', r.returncode == 1 and 'جمود' in r.stderr, r.stderr)

    (d/'ع.arab').write_text('استورد الملفات\nالملفات.اكتب("x.txt", "1")\nاطبع("كتب")\n', encoding='utf-8')
    r = sh('--معزول', 'شغل', 'ع.arab', cwd=d); chk('العزل يمنع', r.returncode == 1 and 'صلاحية' in r.stderr and not (d/'x.txt').exists(), r.stderr)
    r = sh('--معزول', '--اسمح=ملفات', 'شغل', 'ع.arab', cwd=d); chk('الإذن يسمح', r.stdout == 'كتب\n', r.stderr)
    (d/'ل.arab').write_text('طالما صحيح:\n    س = 1\n', encoding='utf-8')
    r = sh('--مهلة=1', 'شغل', 'ل.arab', cwd=d); chk('المهلة', r.returncode == 1 and 'مهلة' in r.stderr, r.stderr)

    lib = d/'lib'; app = d/'app'; lib.mkdir(); app.mkdir()
    (lib/'حزمة.json').write_text('{"اسم": "ترحيب", "إصدار": "1.0.0", "تبعيات": {}}', encoding='utf-8')
    (lib/'ترحيب.arab').write_text('دالة قل():\n    أرجع "أهلاً"\n', encoding='utf-8')
    chk('حزم: إنشاء', sh('حزم', 'انشئ', 'تطبيق', cwd=app).returncode == 0)
    r = sh('حزم', 'أضف', '../lib', cwd=app); chk('حزم: إضافة', r.returncode == 0, r.stderr)
    (app/'م.arab').write_text('استورد ترحيب\nاطبع(ترحيب.قل())\n', encoding='utf-8')
    r = sh('شغل', 'م.arab', cwd=app); chk('حزم: استيراد', r.stdout == 'أهلاً\n', r.stderr)
    import hashlib
    h = hashlib.sha256()
    for n in sorted(['حزمة.json', 'ترحيب.arab']):
        c = (lib/n).read_bytes(); h.update(n.encode() + b'\0' + str(len(c)).encode() + b'\0' + c)
    chk('SHA-256 مطابق لمرجع مستقل', h.hexdigest() in (app/'حزمة.قفل').read_text(encoding='utf-8'))
    chk('حزم: تحقق سليم', sh('حزم', 'تحقق', cwd=app).returncode == 0)
    (app/'حزم/ترحيب/ترحيب.arab').write_text('# عبث\n', encoding='utf-8')
    chk('حزم: كشف العبث', sh('حزم', 'تحقق', cwd=app).returncode == 1)
    (lib/'ترحيب.arab').write_text('دالة قل():\n    أرجع "تغير"\n', encoding='utf-8')
    chk('حزم: القفل يرفض التغير', sh('حزم', 'ثبت', cwd=app).returncode == 1)
    chk('حزم: حدث', sh('حزم', 'حدث', cwd=app).returncode == 0 and sh('شغل', 'م.arab', cwd=app).stdout == 'تغير\n')

    messy = 'دالة ف( ):\n  # تعليق\n  إذا صحيح:\n        أرجع [1,\n     2]\n\n\n\nاطبع(ف())   \n'
    (d/'ن.arab').write_text(messy, encoding='utf-8'); before = sh('شغل', 'ن.arab', cwd=d).stdout
    chk('منسق: يكشف', sh('نسق', 'ن.arab', '--تحقق', cwd=d).returncode == 1)
    sh('نسق', 'ن.arab', cwd=d)
    chk('منسق: نفس السلوك وثابت', sh('شغل', 'ن.arab', cwd=d).stdout == before == '[1, 2]\n' and sh('نسق', 'ن.arab', '--تحقق', cwd=d).returncode == 0)

def lsp(msgs):
    data = b''.join(b'Content-Length: %d\r\n\r\n%s' % (len(x), x) for x in (json.dumps(m, ensure_ascii=False).encode() for m in msgs))
    return subprocess.run([arab, 'خادم_اللغة'], input=data, capture_output=True, timeout=20).stdout.decode()
out = lsp([{'jsonrpc': '2.0', 'id': 1, 'method': 'initialize', 'params': {}},
           {'jsonrpc': '2.0', 'method': 'textDocument/didOpen', 'params': {'textDocument': {'uri': 'file:///a.arab', 'text': 'س = "أ" - 1'}}},
           {'jsonrpc': '2.0', 'method': 'exit'}])
chk('خادم اللغة', 'textDocumentSync' in out and 'publishDiagnostics' in out and 'غير صالحة' in out, out)
print(f'{count} اختبار إضافي، {bad2} فاشل'); sys.exit(1 if bad or bad2 else 0)
