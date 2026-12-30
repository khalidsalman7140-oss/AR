# اختبارات الشبكة الحقيقية: خادم متزامن، ومهام فاشلة، و HTTPS بشهادة موقعة محلياً
import subprocess, pathlib, tempfile, socket, time, threading, urllib.request, ssl, os
root = pathlib.Path(__file__).resolve().parents[1]; arab = os.environ.get('ARAB_BIN') or str(root/'arab'); bad = 0; n = 0
def chk(name, ok, info=''):
    global bad, n; n += 1
    if not ok: bad += 1; print('FAIL', name, info)
with tempfile.TemporaryDirectory() as d:
    d = pathlib.Path(d)
    def write(name, src): (d/name).write_text(src, encoding='utf-8')
    def start(name): p = subprocess.Popen([arab, 'شغل', name], cwd=d, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True); p.stdout.readline(); return p
    write('خ.arab', 'استورد أحداث\nغير_متزامن دالة عالج(ط):\n    انتظر أحداث.نم(0.5)\n    إذا ط["مسار"] == "/خطأ":\n        أرجع 1 // 0\n    أرجع م"رد {ط[\'مسار\']}"\nانتظر أحداث.اخدم(8932, عالج, 62)\n')
    p = start('خ.arab'); results = []
    def get(path):
        s = socket.create_connection(('127.0.0.1', 8932), 5); s.sendall(b'GET ' + path + b' HTTP/1.1\r\n\r\n'); r = b''
        while x := s.recv(4096): r += x
        results.append(r.decode())
    idle = socket.create_connection(('127.0.0.1', 8932), 5)  # عميل خامل لا يحجب غيره
    t0 = time.time(); ts = [threading.Thread(target=get, args=(b'/%d' % i,)) for i in range(60)]
    for t in ts: t.start()
    for t in ts: t.join()
    took = time.time() - t0
    chk('60 طلباً متزامناً', len(results) == 60 and all('رد /' in r for r in results) and took < 4, took)
    idle.close(); results.clear(); get('/خطأ'.encode()); chk('خطأ المعالج = 500', '500' in results[0], results)
    chk('الخادم ينتهي', p.wait(8) == 0, p.stderr.read())
    # ---- فشل لم ينتظره أحد لا يضيع ----
    write('ف.arab', 'غير_متزامن دالة ف():\n    ارم "ضائع"\nف()\n')
    r = subprocess.run([arab, 'شغل', 'ف.arab'], cwd=d, capture_output=True, text=True); chk('فشل غير منتظر', r.returncode == 1 and 'ضائع' in r.stderr, r.stderr)
    # ---- HTTPS ----
    def cert(name, san): subprocess.run(['openssl', 'req', '-x509', '-newkey', 'rsa:2048', '-nodes', '-days', '1', '-keyout', str(d/f'{name}.key'), '-out', str(d/f'{name}.pem'), '-subj', '/CN=test', '-addext', f'subjectAltName={san}'], check=True, capture_output=True)
    cert('ok', 'DNS:localhost'); cert('other', 'DNS:example.invalid')
    def serve(crt, count):
        write('آ.arab', f'استورد الشبكات باسم ش\nدالة ع(ط):\n    أرجع "سر " + ط["مسار"]\nش.اخدم_آمن(8933, ع, "{crt}.pem", "{crt}.key", {count})\n'); return start('آ.arab')
    def client(url, ca):
        write('ع.arab', f'استورد الشبكات باسم ش\nاطبع(ش.احصل("{url}"))\n')
        return subprocess.run([arab, 'شغل', 'ع.arab'], cwd=d, capture_output=True, text=True, timeout=20, env={**os.environ, **({'ARAB_CA_FILE': str(d/ca)} if ca else {})})
    p = serve('ok', 2)
    r = client('https://localhost:8933/a', 'ok.pem'); chk('HTTPS ناجح', r.stdout == 'سر /a\n', r.stderr)
    ctx = ssl.create_default_context(cafile=str(d/'ok.pem'))
    x = urllib.request.urlopen('https://localhost:8933/py', context=ctx, timeout=5).read().decode(); chk('عميل مستقل يقبل خادمنا', x == 'سر /py', x)
    p.wait(8)
    p = serve('ok', 1); r = client('https://localhost:8933/', None); chk('يرفض شهادة غير موثوقة', r.returncode == 1 and 'TLS' in r.stderr, r.stderr + r.stdout); p.kill(); p.wait()
    p = serve('other', 1); r = client('https://localhost:8933/', 'other.pem'); chk('يرفض اسم مضيف خاطئ', r.returncode == 1 and 'TLS' in r.stderr, r.stderr + r.stdout); p.kill(); p.wait()
print(f'{n} اختبار شبكة، {bad} فاشل'); raise SystemExit(1 if bad else 0)
