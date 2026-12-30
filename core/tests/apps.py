import os, subprocess, pathlib, tempfile, json, time, urllib.request, urllib.error
root = pathlib.Path(__file__).resolve().parents[1]; arab = os.environ.get('ARAB_BIN') or str(root/'arab')
r = subprocess.run([arab, 'اختبر', str(root/'apps/البنك')], capture_output=True, text=True, timeout=120); print(r.stdout, r.stderr); assert r.returncode == 0
with tempfile.TemporaryDirectory() as d:
    p = subprocess.Popen([arab, 'شغل', str(root/'apps/المخزون/خادم.arab'), '8765', '4'], cwd=d, stdout=subprocess.PIPE, text=True); p.stdout.readline()
    def call(path, body=None):
        try:
            with urllib.request.urlopen('http://127.0.0.1:8765' + path, data=body, timeout=5) as x: return x.status, json.load(x)
        except urllib.error.HTTPError as e: return e.code, json.load(e)
    item = json.dumps({'اسم': 'قلم', 'كمية': 5}).encode()
    assert call('/items', item)[0] == 201
    assert call('/items', b'{bad')[0] == 400
    assert call('/items') == (200, [{'اسم': 'قلم', 'كمية': 5}])
    assert call('/x')[0] == 404
    assert p.wait(5) == 0
print('خدمة المخزون: 4 طلبات HTTP حقيقية ناجحة')
