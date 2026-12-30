# AUI 1.0: سبع لغات، الأنواع، الأخطاء، المراجع، التوافق، البوابة الشبكية، ومحول يضيفه المستخدم
import os, subprocess, pathlib, tempfile, shutil, json, sys, socket, time
root = pathlib.Path(__file__).resolve().parents[1]; arab = os.environ.get('ARAB_BIN') or str(root/'arab'); bad = n = 0
def chk(name, ok, info=''):
    global bad, n; n += 1
    if os.environ.get('TRACE'): print('..', name, flush=True)
    if not ok: bad += 1; print('FAIL', name, str(info)[:900], flush=True)
tools = {'python': 'python3', 'javascript': 'node', 'java': 'javac', 'csharp': 'dotnet', 'go': 'go', 'cpp': 'g++', 'rust': 'rustc', 'typescript': 'node', 'php': 'php', 'ruby': 'ruby'}
WINE = 'winarab' in arab
PY = os.environ.get('ARAB_PYTHON', 'python3'); NODE = os.environ.get('ARAB_NODE', 'node')
if WINE: tools.update({'python': 'sh', 'javascript': 'sh'})
only = sys.argv[1].split(',') if len(sys.argv) > 1 else [k for k, v in tools.items() if shutil.which(v)]
skipped = [k for k in tools if k not in only]
d = pathlib.Path(tempfile.mkdtemp())/'مشروع'; shutil.copytree(root/'apps/متعدد', d, ignore=shutil.ignore_patterns('.arab', '*.db'))
def program(src, *flags):
    (d/'p.arab').write_text('استورد جسر\n' + src, encoding='utf-8')
    return subprocess.run([arab, *flags, 'شغل', 'p.arab'], cwd=d, capture_output=True, text=True, timeout=280, stdin=subprocess.DEVNULL)
def expect(name, src, out):
    r = program(src); chk(name, r.returncode == 0 and r.stdout == out, r.stdout + r.stderr)
def catch(call, needle):
    return f'حاول:\n    {call}\n    اطبع("لم يفشل")\nالتقط خ:\n    اطبع({json.dumps(needle, ensure_ascii=False)} في خ)\n'
files = {'python': 'تحقق.py', 'javascript': 'notify.js', 'java': 'Tax.java', 'csharp': 'Shipping.cs', 'go': 'stock.go', 'cpp': 'score.cpp', 'rust': 'code.rs', 'typescript': 'pricing.ts', 'php': 'report.php', 'ruby': 'audit.rb'}
tricky = '{"$aui": "ref", "id": 1}'
for lang in only:
    f = files[lang]
    expect(f'{lang}: مصافحة 1.0', f'ج = جسر.ملف("{f}")\nاطبع(ج.معلومات()["البروتوكول"], ج.معلومات()["اللغة"], طول(ج.دوال()) > 0)\n', f'1.0 {lang} True\n')
    expect(f'{lang}: دالة مجهولة', f'ج = جسر.ملف("{f}")\n' + catch('ج.استدع("لا_توجد_أبدا")', 'خطأ من العامل') + 'اطبع(ج.آخر_خطأ()["code"] == -32000)\n', 'True\nTrue\n')
    if lang in ('python', 'javascript', 'java', 'go', 'csharp', 'typescript', 'php', 'ruby'):
        echo = 'echo_value' if lang == 'php' else 'echo'
        expect(f'{lang}: ذهاب وإياب', f'ج = جسر.ملف("{f}")\nق = {{"ا": [1, 2.5, "نص\\n\\"x\\"", صحيح, فارغ], "ب": {{"ج": []}}}}\nاطبع(ج.استدع("{echo}", ق) == ق)\nم = {tricky}\nاطبع(ج.استدع("{echo}", م) == م)\n', 'True\nTrue\n')
if 'python' in only:
    expect('python: مرجع كائن ومبالغ', 'ج = جسر.ملف("تحقق.py")\nس = ج.استدع("cart")\nس.استدع("add", "أ", 3, مبلغ("0.10"))\nم = س.استدع("total")\nاطبع(س.النوع, م == مبلغ("0.30"), نوع(م), س.استدع("names"), طول(س.اقرأ("items")))\n' + catch('س.استدع("add", "ب", 0, "1")', 'الكمية') + 'اطبع(ج.آخر_خطأ()["data"]["type"])\nس.حرر()\n' + catch('س.استدع("total")', 'KeyError'), "Cart True مبلغ ['أ'] 1\nTrue\nValueError\nTrue\n")
    expect('python: عدد ضخم يبقى دقيقاً نصاً', 'ج = جسر.ملف("تحقق.py")\nاطبع(ج.استدع("big"), ج.استدع("echo", 9007199254740993) == 9007199254740993)\n', '1180591620717411303424 True\n')
    expect('مرجع لا ينتقل بين جسرين', 'أ = جسر.ملف("تحقق.py")\nب = جسر.ملف("تحقق.py")\nس = أ.استدع("cart")\n' + catch('ب.استدع("echo", س)', 'جسراً آخر'), 'True\n')
if 'java' in only:
    expect('java: مبلغ دقيق ومرجع واستثناء', 'ج = جسر.ملف("Tax.java")\nاطبع(ج.استدع("vat", مبلغ("0.125"), 100), ج.استدع("invoice", "علي").استدع("label", 7))\n' + catch('ج.استدع("vat", مبلغ("1"), 101)', 'نسبة غير صالحة') + 'اطبع(ج.آخر_خطأ()["data"]["type"])\n' + catch('ج.استدع("vat", "نص", 1)', 'NoSuchMethodException'), '0.12 فاتورة 7 - علي\nTrue\njava.lang.IllegalArgumentException\nTrue\n')
if 'csharp' in only:
    expect('csharp: قاموس ومرجع واستثناء', 'ج = جسر.ملف("Shipping.cs")\nاطبع(ج.استدع("plan", "فيينا")["days"], ج.استدع("parcel", 3).استدع("Cost", مبلغ("0.10")), ج.استدع("parcel", 2).اقرأ("Weight"))\n' + catch('ج.استدع("plan", "")', 'المدينة مطلوبة'), '1 0.60 4\nTrue\n')
if 'go' in only:
    expect('go: مرجع وخطأ مرتجع', 'ج = جسر.ملف("stock.go")\nم = ج.استدع("store", {"ق": 3})\nاطبع(م.استدع("Take", "ق", 2), م.اقرأ("Left"))\n' + catch('م.استدع("Take", "ق", 5)', 'المخزون لا يكفي') + catch('م.استدع("Take", 1)', 'عدد وسائط'), "1 {'ق': 1}\nTrue\nTrue\n")
if 'cpp' in only:
    expect('cpp: أنواع مفحوصة', 'ج = جسر.ملف("score.cpp")\nاطبع(ج.استدع("risk", [1, 2, 100]), ج.استدع("label", 99))\n' + catch('ج.استدع("risk", ["x"])', 'integer') + catch('ج.استدع("risk")', 'argument count'), '97 مراجعة\nTrue\nTrue\n')
if 'rust' in only:
    expect('rust: عربية وذعر لا يقتل العامل', 'ج = جسر.ملف("code.rs")\nأ = ج.استدع("checksum", "ليلى")\n' + catch('ج.استدع("boom")', 'panic') + 'اطبع(ج.استدع("checksum", "ليلى") == أ, طول(أ))\n', 'True\nTrue 8\n')
if 'typescript' in only:
    expect('typescript: دالة بأنواع', 'ج = جسر.ملف("pricing.ts")\nاطبع(ج.استدع("discount", [{"qty": 12, "price": 1}]))\n', '5\n')
if 'php' in only:
    expect('php: مرجع واستثناء', 'ج = جسر.ملف("report.php")\nر = ج.استدع("report")\nر.استدع("add", "أ")\nر.استدع("add", "ب")\nاطبع(ر.استدع("text"), ر.اقرأ("lines"))\n' + catch('ج.استدع("divide", 1, 0)', 'DivisionByZeroError') + catch('ج.استدع("system", "ls")', 'دالة غير موجودة'), "أ | ب ['أ', 'ب']\nTrue\nTrue\n")
if 'ruby' in only:
    expect('ruby: مرجع واستثناء', 'ج = جسر.ملف("audit.rb")\nس = ج.استدع("audit")\nاطبع(س.استدع("record", "دخول"), س.استدع("all"))\n' + catch('ج.استدع("fail_now")', 'سبب واضح') + catch('س.استدع("instance_eval", "1")', 'لا دالة') + catch('ج.استدع("eval", "1")', 'دالة غير موجودة'), "1 ['دخول']\nTrue\nTrue\nTrue\n")
for short, lang, f, call, want in [('جافا', 'java', 'Tax.java', 'استدع("vat", مبلغ("10"), 10)', '1.00'), ('سي_بلس', 'cpp', 'score.cpp', 'استدع("label", 99)', 'مراجعة'),
        ('جو', 'go', 'stock.go', 'استدع("echo", 5)', '5'), ('رست', 'rust', 'code.rs', 'استدع("checksum", "a")', 'e40c292c'), ('سي_شارب', 'csharp', 'Shipping.cs', 'استدع("echo", "x")', 'x')]:
    if lang in only:
        expect(f'اختصار جسر.{short}', f'اطبع(جسر.{short}("{f}").{call})\n', want + '\n')
# فحص التوافق الرسمي على مضيف كل لغة بعد بنائه
for lang in only:
    f = files[lang]; program(f'جسر.ملف("{f}")\n')
    if lang == 'typescript':
        cmd = [NODE, '--experimental-strip-types', '--no-warnings', str(root/'lib/جسر/javascript/host.js'), str(d/f)]
    elif lang in ('php', 'ruby'):
        cmd = [tools[lang], str(root/'lib/جسر'/lang/('host.php' if lang == 'php' else 'host.rb')), str(d/f)]
    elif lang in ('python', 'javascript'):
        cmd = [PY if lang == 'python' else NODE, str(root/'lib/جسر'/lang/('host.py' if lang == 'python' else 'host.js')), str(d/f)]
    else:
        built = [p.parent for p in (d/'.arab/cache').glob(f'{lang}-*/جاهز')]
        if not built: chk(f'{lang}: لم يُبن', False); continue
        o = built[0]
        cmd = ['java', '-Dfile.encoding=UTF-8', '-cp', str(o), 'AuiHost', 'Tax'] if lang == 'java' else ['dotnet', str(o/'bin/host.dll')] if lang == 'csharp' else [str(o/'worker')]
    r = subprocess.run([arab, 'توافق', *cmd], cwd=d, capture_output=True, text=True, timeout=120)
    chk(f'{lang}: توافق AUI', r.returncode == 0 and '6 ناجحة' in r.stdout, r.stdout + r.stderr)
# محول يضيفه المستخدم داخل مشروعه دون لمس النواة
if 'python' in only:
    (d/'جسور').mkdir(exist_ok=True)
    (d/'جسور/shell.json').write_text(json.dumps({'أداة': PY, 'امتدادات': ['.upper'], 'تشغيل': ['{tool}', '-u', '{host}/upper.py']}), encoding='utf-8')
    (d/'جسور/upper.py').write_text('import sys, json\nfor line in sys.stdin:\n    r = json.loads(line)\n    out = {"protocol": "1.0", "language": "upper"} if r["method"] == "aui.hello" else str(r["params"][0]).upper()\n    print(json.dumps({"jsonrpc": "2.0", "id": r["id"], "result": out}), flush=True)\n', encoding='utf-8')
    (d/'x.upper').write_text('', encoding='utf-8')
    expect('محول المشروع', 'اطبع("shell" في جسر.اللغات(), جسر.ملف("x.upper").استدع("f", "abc"))\n', 'True ABC\n')
    r = program('جسر.افتح("كوبول", "x")\n'); chk('لغة مجهولة', r.returncode == 1 and 'لا محول' in r.stderr and 'python' in r.stderr, r.stderr)
if 'java' in only:
    (d/'Broken.java').write_text('public class Broken { oops }\n', encoding='utf-8')
    r = program('جسر.ملف("Broken.java")\n'); chk('خطأ البناء يظهر', r.returncode == 1 and 'فشل بناء' in r.stderr and 'Broken.java' in r.stderr, r.stderr)
if 'java' in only:  # لغة نظام غير مثبتة مع مسار عربي (كما يحدث داخل VS Code)
    for locale in ('en_US.UTF-8', 'C', 'xx_XX.UTF-8'):
        shutil.rmtree(d/'.arab', ignore_errors=True)
        (d/'p.arab').write_text('استورد جسر\nاطبع(جسر.ملف("Tax.java").استدع("invoice", "علي").استدع("label", 1))\n', encoding='utf-8')
        r = subprocess.run([arab, 'شغل', 'p.arab'], cwd=d, capture_output=True, text=True, encoding='utf-8', timeout=200, env={**os.environ, 'LANG': locale, 'LC_ALL': ''})
        chk(f'java: مسار عربي مع LANG={locale}', r.stdout == 'فاتورة 1 - علي\n', r.stdout + r.stderr)
# البوابة الشبكية برمز سري
if 'python' in only:
    s = socket.socket(); s.bind(('127.0.0.1', 0)); port = s.getsockname()[1]; s.close()
    token = 'سر-طويل-للاختبار-123456'
    g = subprocess.Popen([arab, 'جسر-خادم', str(port), '--', PY, '-u', str(root/'lib/جسر/python/host.py'), 'math'], env={**os.environ, 'ARAB_TOKEN': token}, stdout=subprocess.PIPE, text=True); g.stdout.readline()
    expect('بوابة: استدعاء بعيد', f'ب = جسر.شبكة("127.0.0.1", {port}, "{token}")\nاطبع(ب.استدع("factorial", 6), ب.معلومات()["اللغة"])\nج = جسر.شبكة("127.0.0.1", {port}, "{token}")\nاطبع(ج.استدع("sqrt", 49))\n', '720 python\n7.0\n')
    r = program(f'جسر.شبكة("127.0.0.1", {port}, "رمز-خاطئ-خاطئ-خاطئ")\n'); chk('بوابة: رمز خاطئ', r.returncode == 1 and 'المصادقة' in r.stderr, r.stderr)
    with socket.create_connection(('127.0.0.1', port), 5) as c:
        c.sendall(b'{"jsonrpc":"2.0","id":1,"method":"sqrt","params":[4]}\n'); got = c.recv(500)
    chk('بوابة: لا تنفيذ دون مصافحة', b'unauthorized' in got and b'"result"' not in got, got)
    g.kill(); g.wait()
    r = subprocess.run([arab, 'جسر-خادم', str(port), '--', 'true'], env={**os.environ, 'ARAB_TOKEN': 'قصير'}, capture_output=True, text=True, timeout=10); chk('بوابة: ترفض رمزاً قصيراً', r.returncode == 2, r.stderr)
    r = program('جسر.ملف("تحقق.py")\n', '--معزول'); chk('العزل يمنع', r.returncode == 1 and 'صلاحية' in r.stderr, r.stderr)
# المشروع المتكامل
if all(k in only for k in ("python", "javascript", "java", "csharp", "go", "cpp", "rust")):
    for p in d.glob('*.db'): p.unlink()
    r = subprocess.run([arab, 'شغل', 'رئيسي.arab'], cwd=d, capture_output=True, text=True, timeout=280)
    out = r.stdout.split('\n')
    chk('مشروع سبع لغات', r.returncode == 0 and json.loads(out[0])['المجموع'] == '58.40' and out[1] == 'رُفض: True' and out[2] == 'طلبات محفوظة: 1', r.stdout + r.stderr)
print(f'{n} اختبار AUI ({", ".join(only)})، {bad} فاشل' + (f'، لغات غير مثبتة: {", ".join(skipped)}' if skipped else '')); sys.exit(1 if bad else 0)
