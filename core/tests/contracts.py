# اختبار العقد: كل دالة في السجل الفعلي تُستدعى بمدخلات خاطئة وعدائية.
# المقبول: خطأ عربي يمكن التقاطه أو نتيجة. المرفوض: انهيار (إشارة) أو خطأ من كاشف الذاكرة.
import os, subprocess, pathlib, tempfile, json, sys
from concurrent.futures import ThreadPoolExecutor
root = pathlib.Path(__file__).resolve().parents[1]; arab = os.environ.get('ARAB_BIN') or str(root/'arab')
reg = json.loads(subprocess.run([arab, 'سجل'], capture_output=True, text=True, check=True).stdout)
ARGS = ['', '1', '-1', '0', '9223372036854775807', '1.5', '"x"', '""', 'فارغ', 'صحيح', '[]', '[1, "ا"]', '{}', '{"ا": 1}',
        '"x", 1', '1, "x"', '[], []', '"x", "x"', '-1, -1', 'فارغ, فارغ', '"a", "b", "c"', '1, 2, 3, 4, 5', 'دالة(س): س', '[1], دالة(س): س', '"x" * 100000']
targets = [('', f) for f in reg['مدمجة']] + [(m, f) for m, fs in reg['مكتبات'].items() for f in fs]
# دوال القيم: تُستخرج من المصدر حتى لا تُنسى دالة جديدة
import re
source = (root/'src/stdlib.hpp').read_text(encoding='utf-8')
section = source[source.index('inline Value VM::method('):source.index('// ---- JSON ----')]
kinds = {'"abc ا"': section[section.index('K::Str'):section.index('K::List')], '[3, 1, 2]': section[section.index('K::List'):section.index('K::Dict')],
         '{"ا": 1}': section[section.index('K::Dict'):section.index('K::Gen')]}
for receiver, text in kinds.items():
    targets += [('=' + receiver, n) for n in re.findall(r'n == "([^"]+)"', text)]
targets += [('=ق', n) for n in ['نفذ', 'استعلم', 'جدول', 'احفظ', 'معاملة', 'أغلق']]
def run(target):
    module, fn = target
    if module == '=ق': prefix, call = 'استورد قواعد_البيانات\nق = قواعد_البيانات.اتصل(":memory:")\n', f'ق.{fn}'
    elif module.startswith('='): prefix, call = f'ق = {module[1:]}\n', f'ق.{fn}'
    else: prefix, call = (f'استورد {module} باسم م\n' if module else ''), (f'م.{fn}' if module else fn)
    body = prefix + ''.join(f'حاول:\n    {call}({a})\nالتقط خ:\n    تأكد(طول(نص(خ)) > 0)\n' for a in ARGS)
    d = pathlib.Path(tempfile.mkdtemp()); (d/'t.arab').write_text(body, encoding='utf-8')
    try:
        r = subprocess.run([arab, '--مهلة=8', 'شغل', 't.arab'], cwd=d, capture_output=True, text=True, errors='replace', timeout=60, stdin=subprocess.DEVNULL, env={**os.environ, 'ASAN_OPTIONS': 'detect_leaks=0:allocator_may_return_null=1'})
    except subprocess.TimeoutExpired:
        return target, 'تعليق', ''
    crash = r.returncode < 0 or r.returncode not in (0, 1) or 'Sanitizer' in r.stderr or 'runtime error:' in r.stderr
    status = 'انهيار' if crash else 'مهلة' if 'انتهت مهلة' in r.stderr else 'سليم' if r.returncode == 0 else 'توقف'
    return target, status, r.stderr[-700:]
with ThreadPoolExecutor(4) as pool: results = list(pool.map(run, targets))
bad = [x for x in results if x[1] in ('انهيار', 'تعليق')]
for t, s, e in bad: print('FAIL', t, s, e)
stopped = [(t, e.strip().splitlines()[0] if e.strip() else '') for t, s, e in results if s != 'سليم' and s not in ('انهيار', 'تعليق')]
out = os.environ.get('CONTRACT_REPORT')
if out: pathlib.Path(out).write_text(json.dumps([{'خدمة': (m + '.' if m else '') + f, 'حالة': s} for (m, f), s, _ in results], ensure_ascii=False, indent=1), encoding='utf-8')
for t, e in stopped: print('  توقف البرنامج:', '.'.join(filter(None, t)), '|', e[:160])
print(f'{len(targets)} خدمة × {len(ARGS)} مدخلاً، {len(bad)} فاشل'); sys.exit(1 if bad else 0)
