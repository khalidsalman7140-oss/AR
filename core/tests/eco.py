# الاكتشاف والمكتبات الخارجية (تحتاج اتصالاً بمستودعي pip و npm)
import os, subprocess, pathlib, tempfile, json, sys
root = pathlib.Path(__file__).resolve().parents[1]; arab = os.environ.get('ARAB_BIN') or str(root/'arab'); bad = n = 0
def chk(name, ok, info=''):
    global bad, n; n += 1
    if not ok: bad += 1; print('FAIL', name, str(info)[:900])
d = pathlib.Path(tempfile.mkdtemp())/'م'; d.mkdir()
def sh(*a): return subprocess.run([arab, *a], cwd=d, capture_output=True, text=True, timeout=280, stdin=subprocess.DEVNULL)
r = sh('اكتشف'); chk('اكتشاف الأدوات', r.returncode == 0 and 'python: Python 3' in r.stdout and 'javascript: v' in r.stdout, r.stdout + r.stderr)
r = sh('اكتشف', 'excel'); chk('توصية', 'openpyxl' in r.stdout and 'exceljs' in r.stdout and 'arab حزم خارجي' in r.stdout, r.stdout)
chk('لا توصية', sh('اكتشف', 'زززز').returncode == 1)
r = sh('حزم', 'خارجي', 'python', 'openpyxl@3.1.5'); chk('تثبيت بايثون', r.returncode == 0, r.stdout + r.stderr)
r = sh('حزم', 'خارجي', 'js', 'date-fns@3.6.0'); chk('تثبيت جافاسكريبت', r.returncode == 0, r.stdout + r.stderr)
lock = json.loads((d/'حزمة.خارجية.قفل').read_text(encoding='utf-8')); chk('قفل بإصدارات كاملة', 'openpyxl==3.1.5' in lock['python'] and any(x.startswith('et') for x in lock['python']) and 'date-fns@3.6.0' in lock['js'], lock)
(d/'إكسل.py').write_text('import openpyxl\ndef make(path, rows):\n    wb = openpyxl.Workbook(); ws = wb.active\n    for row in rows: ws.append(row)\n    wb.save(path); return openpyxl.load_workbook(path).active.max_row\n', encoding='utf-8')
(d/'p.arab').write_text('استورد جسر\nاطبع(جسر.ملف("إكسل.py").استدع("make", "ت.xlsx", [["اسم", "مبلغ"], ["ليلى", 10]]))\nاطبع(جسر.جافاسكريبت("date-fns").استدع("isLeapYear", "2028-01-01"))\n', encoding='utf-8')
r = sh('شغل', 'p.arab'); chk('الجسر يستعمل مكتبات المشروع', r.stdout == '2\nTrue\n' and (d/'ت.xlsx').stat().st_size > 1000, r.stdout + r.stderr)
import shutil; shutil.rmtree(d/'.arab')
r = sh('حزم', 'ثبت'); chk('إعادة الإنتاج من القفل', r.returncode == 0 and json.loads((d/'حزمة.خارجية.قفل').read_text(encoding='utf-8')) == lock, r.stdout + r.stderr)
for spec in ['--index-url=http://x', 'a;rm', '../x', 'a b']:
    r = sh('حزم', 'خارجي', 'python', spec); chk('يرفض ' + spec, r.returncode != 0, r.stdout + r.stderr)
r = sh('حزم', 'خارجي', 'python', 'no-such-package-arab-xyz'); chk('مكتبة غير موجودة تفشل بوضوح', r.returncode == 1 and 'فشل' in r.stderr, r.stderr[:300])
print(f'{n} اختبار منظومة الحزم، {bad} فاشل'); sys.exit(1 if bad else 0)
