#!/usr/bin/env python3
"""بوابات الإصدار. الاستعمال: gate.py <النواة|البرامج|الشبكة|الملخص> [مجموعة...]
النواة: لا برامج خارجية ولا إنترنت (تُشغَّل داخل فضاء شبكة معزول). البرامج: تحتاج مترجمات اللغات. الشبكة: تحتاج pip و npm."""
import datetime, fcntl, hashlib, json, os, pathlib, platform, re, shutil, socket, struct, subprocess, sys

ROOT = pathlib.Path(__file__).resolve().parents[1]
ENGINE = ROOT / 'vscode-extension/bin/linux-x64/arab'
VERSION = json.loads((ROOT / 'vscode-extension/package.json').read_text(encoding='utf-8'))['version']
OUT = ROOT / 'reports' / VERSION
GROUPS = {'النواة': ['run', 'net', 'apps', 'dev', 'intent', 'contracts', 'security'], 'البرامج': ['bridge', 'aui'], 'الشبكة': ['eco']}

def loopback_up():
    # داخل unshare -n تكون lo مطفأة
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    flags = struct.unpack('16sH', fcntl.ioctl(s, 0x8913, struct.pack('16sH14s', b'lo', 0, b''))[:18])[1]
    fcntl.ioctl(s, 0x8914, struct.pack('16sH14s', b'lo', flags | 1, b''))

def online():
    try:
        socket.create_connection(('1.1.1.1', 443), 3).close(); return True
    except OSError:
        return False

def run(group, tests):
    OUT.mkdir(parents=True, exist_ok=True)
    if group == 'النواة':
        loopback_up()
        if online():
            raise SystemExit('النواة يجب أن تعمل دون إنترنت: شغّلها بـ unshare -n')
    for test in tests or GROUPS[group]:
        started = datetime.datetime.now(datetime.timezone.utc)
        env = {**os.environ, 'ARAB_BIN': str(ENGINE), 'CONTRACT_REPORT': str(OUT / 'contracts-detail.json')}
        try:
            r = subprocess.run([sys.executable, str(ROOT / 'core/tests' / f'{test}.py')], capture_output=True, text=True, errors='replace', env=env, timeout=285, stdin=subprocess.DEVNULL)
            code, out = r.returncode, r.stdout + r.stderr
        except subprocess.TimeoutExpired:
            code, out = 'مهلة', ''
        (OUT / f'{test}.log').write_text(out, encoding='utf-8')
        counts = [(int(a), int(b)) for a, b in re.findall(r'(\d+) (?:خدمة × \d+ مدخلاً|اختبار[^،\n]*)، (\d+) فاشل', out)]
        record = {'المجموعة': group, 'الاختبار': test, 'الأمر': f'python3 core/tests/{test}.py', 'الرمز': code,
                  'الحالات': sum(a for a, _ in counts), 'الفاشلة': sum(b for _, b in counts), 'دون_إنترنت': group == 'النواة',
                  'الوقت': started.isoformat(timespec='seconds')}
        (OUT / f'{test}.json').write_text(json.dumps(record, ensure_ascii=False), encoding='utf-8')
        print(test, 'نجح' if code == 0 else 'فشل', record['الحالات'], 'حالة', flush=True)

def summary():
    records = [json.loads(p.read_text(encoding='utf-8')) for p in sorted(OUT.glob('*.json')) if p.name not in ('contracts-detail.json', 'summary.json')]
    sha = lambda p: hashlib.sha256(p.read_bytes()).hexdigest()
    tool = lambda *c: (subprocess.run(c, capture_output=True, text=True).stdout.split('\n')[0] if shutil.which(c[0]) else 'غير مثبت')
    data = {'الإصدار': VERSION, 'البيئة': {'النظام': platform.platform(), 'المعالج': os.cpu_count(), **{c[0]: tool(*c) for c in (['python3', '--version'], ['node', '--version'], ['javac', '-version'], ['go', 'version'], ['rustc', '--version'], ['g++', '--version'], ['dotnet', '--version'], ['php', '--version'], ['ruby', '--version'])}},
            'البصمات': {str(p.relative_to(ROOT)): sha(p) for p in sorted((ROOT / 'vscode-extension/bin').glob('*/arab*')) + sorted((ROOT / 'dist').glob(f'arab-lang-{VERSION}.vsix'))},
            'النتائج': records}
    (OUT / 'summary.json').write_text(json.dumps(data, ensure_ascii=False, indent=1), encoding='utf-8')
    for r in records:
        print(r['المجموعة'], r['الاختبار'], r['الرمز'], r['الحالات'], r['الفاشلة'])

if __name__ == '__main__':
    if len(sys.argv) < 2 or sys.argv[1] not in (*GROUPS, 'الملخص'):
        raise SystemExit(__doc__)
    summary() if sys.argv[1] == 'الملخص' else run(sys.argv[1], sys.argv[2:])
