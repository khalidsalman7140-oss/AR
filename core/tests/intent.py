# البناء من النية: توليد، اختبار، تشغيل HTTP حقيقي، أمان، تغيير المخطط، رفض الأوصاف الخاطئة
import os, subprocess, pathlib, tempfile, json, time, sys, socket, urllib.request as u, urllib.parse, urllib.error
root = pathlib.Path(__file__).resolve().parents[1]; arab = os.environ.get('ARAB_BIN') or str(root/'arab'); bad = n = 0
def chk(name, ok, info=''):
    global bad, n; n += 1
    if not ok: bad += 1; print('FAIL', name, str(info)[:600])
def sh(cwd, *a): return subprocess.run([arab, *a], cwd=cwd, capture_output=True, text=True, timeout=90, stdin=subprocess.DEVNULL)
def port():
    s = socket.socket(); s.bind(('127.0.0.1', 0)); p = s.getsockname()[1]; s.close(); return p
class Server:
    def __init__(s, d):
        s.port = port(); s.p = subprocess.Popen([arab, 'شغل', 'رئيسي.arab', str(s.port)], cwd=d, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
        for _ in range(100):
            try: socket.create_connection(('127.0.0.1', s.port), 1).close(); return
            except OSError: time.sleep(0.1)
        raise RuntimeError('لم يقلع الخادم: ' + s.p.stderr.read())
    def call(s, method, path, body=None, headers={}, raw=None):
        data = raw if raw is not None else None if body is None else json.dumps(body, ensure_ascii=False).encode()
        r = u.Request(f'http://127.0.0.1:{s.port}' + urllib.parse.quote(path), data=data, method=method, headers={'Content-Type': 'application/json', **headers})
        try:
            with u.urlopen(r, timeout=8) as x: t = x.read().decode(); return x.status, json.loads(t) if t[:1] in '[{' else t
        except urllib.error.HTTPError as e: return e.code, json.loads(e.read().decode())
    def stop(s): s.p.kill(); s.p.wait()
with tempfile.TemporaryDirectory() as tmp:
    d = pathlib.Path(tmp)
    for spec in sorted((root/'apps/نية').glob('*.نية')):
        out = d/spec.stem
        r = sh(d, 'نية', str(spec), str(out)); chk(f'توليد {spec.stem}', r.returncode == 0, r.stdout + r.stderr)
        r = sh(d, 'اختبر', str(out)); chk(f'اختبارات {spec.stem}', r.returncode == 0 and 'تنبيه' not in r.stdout, r.stdout + r.stderr)
    shop = d/'متجر'; s = Server(shop)
    chk('الواجهة', '<html' in s.call('GET', '/')[1])
    chk('المخطط', [e['اسم'] for e in s.call('GET', '/api/schema')[1]['الكيانات']] == ['عميل', 'منتج', 'طلب'])
    st, c = s.call('POST', '/api/عميل', {'الاسم': 'ليلى'}); chk('إنشاء', st == 201 and c['معرف'] == 1, c)
    st, p = s.call('POST', '/api/منتج', {'الاسم': 'قلم', 'السعر': '2.50', 'التكلفة': '1'}); chk('افتراضي ومبلغ', st == 201 and p['الكمية'] == 0 and p['السعر'] == '2.50', p)
    for name, body, want in [('شرط', {'الاسم': 'دفتر', 'السعر': '1', 'التكلفة': '3'}, 'الشرط'), ('فريد', {'الاسم': 'قلم', 'السعر': '2'}, 'فريد'),
                             ('سالب', {'الاسم': 'x', 'السعر': '-1'}, 'أقل'), ('عشري للمال', {'الاسم': 'x', 'السعر': 1.5}, 'مبلغ'),
                             ('كسر للصحيح', {'الاسم': 'x', 'السعر': '1', 'الكمية': 1.5}, 'صحيح'), ('حقل دخيل', {'الاسم': 'x', 'السعر': '1', 'z': 1}, 'غير معروف'),
                             ('مطلوب', {'السعر': '1'}, 'مطلوب')]:
        st, r = s.call('POST', '/api/منتج', body); chk('رفض ' + name, st == 400 and want in r['خطأ'], (st, r))
    st, r = s.call('POST', '/api/طلب', {'العميل': 99, 'المنتج': 1, 'العدد': 1, 'التاريخ': '2026-12-25'}); chk('مرجع مفقود', st == 400, r)
    st, r = s.call('POST', '/api/طلب', {'العميل': 1, 'المنتج': 1, 'العدد': 1, 'التاريخ': '25/12'}); chk('تاريخ خاطئ', st == 400 and 'تاريخ' in r['خطأ'], r)
    chk('طلب صحيح', s.call('POST', '/api/طلب', {'العميل': 1, 'المنتج': 1, 'العدد': 3, 'التاريخ': '2026-12-25'})[0] == 201)
    chk('حماية المرجع', s.call('DELETE', '/api/عميل/1')[0] == 400)
    st, r = s.call('PUT', '/api/منتج/1', {'الاسم': 'قلم', 'السعر': '3', 'التكلفة': '1', 'الكمية': 7}); chk('تعديل', st == 200 and r['الكمية'] == 7, r)
    chk('غير موجود', s.call('GET', '/api/منتج/55')[0] == 404 and s.call('GET', '/api/x')[0] == 404)
    inj = "x'); DROP TABLE \"عميل\"; --"; chk('حقن SQL يخزن نصاً', s.call('POST', '/api/عميل', {'الاسم': inj})[1]['الاسم'] == inj and s.call('GET', '/api/عميل')[0] == 200)
    chk('معرف خبيث', s.call('GET', '/api/عميل/1 OR 1=1')[0] == 400)
    chk('CSRF أصل أجنبي', s.call('POST', '/api/عميل', {'الاسم': 'مهاجم'}, {'Origin': 'http://evil.example'})[0] == 403)
    chk('CSRF نوع محتوى', s.call('POST', '/api/عميل', headers={'Content-Type': 'text/plain'}, raw='{"الاسم":"مهاجم"}'.encode())[0] == 403)
    chk('إعادة ربط DNS', s.call('GET', '/api/عميل', headers={'Host': 'evil.example'})[0] == 403)
    chk('JSON تالف', s.call('POST', '/api/عميل', raw=b'{bad')[0] == 400)
    chk('لم يدخل المهاجم', all(x['الاسم'] != 'مهاجم' for x in s.call('GET', '/api/عميل')[1]))
    s.stop()
    s = Server(shop); st, o = s.call('GET', '/api/openapi.json'); chk('OpenAPI', st == 200 and o['openapi'] == '3.0.3' and '/api/منتج/{id}' in o['paths'] and 'security' not in o, o); s.stop()
    # ---- تسجيل الدخول والصلاحيات ----
    (d/'a.نية').write_text('مشروع آمن\nأدوار: مدير، موظف\n\nكيان منتج:\n    الاسم: نص، مطلوب\n\nكيان راتب:\n    المبلغ: مبلغ، مطلوب\n    يقرأ: مدير\n\nكيان ملاحظة:\n    النص: نص، مطلوب\n    يكتب: مدير، موظف\n', encoding='utf-8')
    sec = d/'آمن'; r = sh(d, 'نية', 'a.نية', str(sec)); chk('توليد بأدوار', r.returncode == 0, r.stdout + r.stderr)
    r = sh(sec, 'اختبر', '.'); chk('اختبارات الأدوار', r.returncode == 0 and 'تنبيه' not in r.stdout, r.stdout + r.stderr)
    def adduser(name, role, pw): return subprocess.run([arab, 'شغل', 'مستخدم.arab', name, role], cwd=sec, input=pw + '\n', capture_output=True, text=True, timeout=60)
    chk('إضافة مدير', adduser('سارة', 'مدير', 'كلمة-قوية-1').returncode == 0); chk('إضافة موظف', adduser('علي', 'موظف', 'كلمة-قوية-2').returncode == 0)
    chk('كلمة قصيرة مرفوضة', adduser('x', 'مدير', '123').returncode == 1); chk('دور مجهول مرفوض', adduser('x', 'ملك', 'كلمة-قوية-3').returncode == 1)
    chk('كلمة السر غير مخزنة نصاً', 'كلمة-قوية-1'.encode() not in (sec/'بيانات.db').read_bytes())
    s = Server(sec); auth = lambda t: {'Authorization': 'Bearer ' + t}
    chk('بلا دخول 401', s.call('GET', '/api/منتج')[0] == 401 and s.call('POST', '/api/منتج', {'الاسم': 'x'})[0] == 401)
    chk('رمز مزيف 401', s.call('GET', '/api/منتج', headers=auth('0' * 64))[0] == 401)
    chk('كلمة خاطئة', s.call('POST', '/api/login', {'اسم': 'سارة', 'كلمة': 'خطأخطأخطأ'})[0] == 401)
    boss = s.call('POST', '/api/login', {'اسم': 'سارة', 'كلمة': 'كلمة-قوية-1'})[1]['رمز']; emp = s.call('POST', '/api/login', {'اسم': 'علي', 'كلمة': 'كلمة-قوية-2'})[1]['رمز']
    chk('المدير يكتب', s.call('POST', '/api/منتج', {'الاسم': 'قلم'}, auth(boss))[0] == 201 and s.call('POST', '/api/راتب', {'المبلغ': '900'}, auth(boss))[0] == 201)
    chk('الموظف يقرأ ولا يكتب', s.call('GET', '/api/منتج', headers=auth(emp))[0] == 200 and s.call('POST', '/api/منتج', {'الاسم': 'y'}, auth(emp))[0] == 403 and s.call('DELETE', '/api/منتج/1', headers=auth(emp))[0] == 403)
    chk('الرواتب للمدير', s.call('GET', '/api/راتب', headers=auth(emp))[0] == 403 and s.call('GET', '/api/راتب', headers=auth(boss))[0] == 200)
    chk('صلاحية كتابة مخصصة', s.call('POST', '/api/ملاحظة', {'النص': 'ن'}, auth(emp))[0] == 201)
    chk('خروج يبطل الرمز', s.call('POST', '/api/logout', {}, auth(emp))[0] == 200 and s.call('GET', '/api/منتج', headers=auth(emp))[0] == 401)
    codes = [s.call('POST', '/api/login', {'اسم': 'علي', 'كلمة': 'تخمين-خاطئ'})[0] for _ in range(6)]; chk('قفل بعد المحاولات', codes == [401] * 5 + [429], codes)
    chk('OpenAPI يعلن الأمان', 'security' in s.call('GET', '/api/openapi.json')[1]); chk('صفحة الدخول', 'id="login"' in s.call('GET', '/')[1]); s.stop()
    (d/'b.نية').write_text('مشروع ب\nأدوار: مدير\nكيان أ:\n    ن: نص\n    يقرأ: غريب\n', encoding='utf-8'); r = sh(d, 'نية', 'b.نية', 'bad_role'); chk('دور غير معرّف', r.returncode == 1 and 'غريب' in r.stdout, r.stdout + r.stderr)
    # تغيير النية: حقل جديد وقاعدة خاصة، والبيانات القديمة تبقى
    spec = (root/'apps/نية/متجر.نية').read_text(encoding='utf-8')
    (d/'v2.نية').write_text(spec.replace('    الهاتف: نص، فريد\n', '    الهاتف: نص، فريد\n    المدينة: نص\n'), encoding='utf-8')
    rules = shop/'قواعد.arab'
    rules.write_text('دالة قبل_الحفظ(كيان, سجل):\n    إذا كيان == "عميل" و سجل["الاسم"] == "محظور":\n        ارم "اسم محظور"\n    أرجع سجل\n', encoding='utf-8')
    r = sh(d, 'نية', 'v2.نية', str(shop)); chk('إعادة التوليد تشرح الأثر', r.returncode == 0 and 'عميل.المدينة' in r.stdout, r.stdout + r.stderr)
    chk('القواعد الخاصة محفوظة', 'محظور' in rules.read_text(encoding='utf-8'))
    s = Server(shop); rows = s.call('GET', '/api/عميل')[1]
    chk('البيانات باقية بعد الترحيل', rows[0]['الاسم'] == 'ليلى' and rows[0]['المدينة'] is None, rows)
    chk('القاعدة الخاصة تعمل', s.call('POST', '/api/عميل', {'الاسم': 'محظور'})[0] == 400); s.stop()
    engine = shop/'محرك.arab'; engine.write_text(engine.read_text(encoding='utf-8') + '# تعديلي\n', encoding='utf-8')
    r = sh(d, 'نية', 'v2.نية', str(shop)); chk('لا يمحو تعديلاً يدوياً', r.returncode == 1 and 'يدوياً' in r.stdout and 'تعديلي' in engine.read_text(encoding='utf-8'), r.stdout)
    for name, text, want in [('بلا مشروع', 'كيان أ:\n    ب: نص\n', 'مشروع'), ('نوع مجهول', 'مشروع م\nكيان أ:\n    ب: لون\n', 'سطر 3'),
            ('مرجع مجهول', 'مشروع م\nكيان أ:\n    ب: مرجع ج\n', 'سطر 3'), ('اسم خطر', 'مشروع م\nكيان أ"؛drop:\n    ب: نص\n', 'سطر 2'),
            ('كلمة محجوزة', 'مشروع م\nكيان أ:\n    من: نص\n', 'سطر 3'), ('شرط فاسد', 'مشروع م\nكيان أ:\n    ب: عدد\n    شرط: ب >\n', 'الشروط')]:
        (d/'x.نية').write_text(text, encoding='utf-8'); r = sh(d, 'نية', 'x.نية', 'bad_' + str(n)); chk('رفض ' + name, r.returncode == 1 and want in r.stdout + r.stderr, r.stdout + r.stderr)
print(f'{n} اختبار نية، {bad} فاشل'); sys.exit(1 if bad else 0)
