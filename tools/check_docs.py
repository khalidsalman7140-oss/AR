#!/usr/bin/env python3
"""يشغّل كل مثال ```arab في الدليل؛ يفشل إن تعطل أي منها."""
import pathlib, re, subprocess, sys, tempfile
ROOT = pathlib.Path(__file__).resolve().parents[1]
engine = sys.argv[1] if len(sys.argv) > 1 else str(ROOT / 'vscode-extension/bin/linux-x64/arab')
bad = total = 0
for name in ('GUIDE_AR.md', 'core/SPEC_AR.md'):
    for i, code in enumerate(re.findall(r'```arab\n(.*?)```', (ROOT / name).read_text(encoding='utf-8'), re.S), 1):
        total += 1
        d = pathlib.Path(tempfile.mkdtemp()); (d / 'm.arab').write_text(code, encoding='utf-8')
        r = subprocess.run([engine, 'شغل', 'm.arab'], cwd=d, capture_output=True, text=True, timeout=20)
        if r.returncode:
            bad += 1; print('FAIL', name, i, r.stderr[:300])
print(f'{total} مثالاً، {bad} فاشل'); sys.exit(1 if bad else 0)
