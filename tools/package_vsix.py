#!/usr/bin/env python3
"""يبني VSIX بأسماء ASCII فقط ثم يتحقق منه. المصدر لا يتغير أبداً."""
import hashlib, json, os, pathlib, shutil, subprocess, sys, tempfile, zipfile

ROOT = pathlib.Path(__file__).resolve().parents[1]
EXT = ROOT / 'vscode-extension'
SKIP = {'node_modules', 'tests', '__pycache__', '.pytest_cache', '.vscode-test'}

def ascii_name(relative: str) -> str:
    """يبقي المجلدات اللاتينية ويستبدل كل جزء غير لاتيني ببصمة ثابتة منه."""
    parts = []
    for part in relative.split('/'):
        if part.isascii():
            parts.append(part)
        else:
            suffix = pathlib.PurePosixPath(part).suffix
            suffix = suffix if suffix.isascii() else '.bin'
            parts.append('u-' + hashlib.sha256(part.encode()).hexdigest()[:12] + suffix)
    return '/'.join(parts)

def stage(target: pathlib.Path) -> list:
    table = []
    for path in sorted(EXT.rglob('*')):
        rel = path.relative_to(EXT)
        if not path.is_file() or SKIP & set(rel.parts) or path.suffix in {'.pyc', '.vsix', '.pdb', '.tmp'}:
            continue
        name = rel.as_posix()
        stored = ascii_name(name)
        if stored != name:
            table.append([stored, name])
        out = target / stored
        out.parent.mkdir(parents=True, exist_ok=True)
        if out.exists():
            raise SystemExit(f'تعارض بعد التسمية: {name}')
        shutil.copy2(path, out)
    manifest = json.loads((target / 'package.json').read_text(encoding='utf-8'))
    manifest['files'] = sorted(set(manifest['files']) | {'names.json', 'restore.js'})
    (target / 'package.json').write_text(json.dumps(manifest, ensure_ascii=False, indent=2), encoding='utf-8')
    (target / 'names.json').write_text(json.dumps(table, ensure_ascii=False, indent=1), encoding='utf-8')
    return table

def verify(vsix: pathlib.Path) -> None:
    with zipfile.ZipFile(vsix) as z:
        names = z.namelist()
        problems = [n for n in names if not n.isascii() or '?' in n or '\\' in n]
        lowered = [n.lower() for n in names]
        problems += sorted({n for n in lowered if lowered.count(n) > 1})
        if problems:
            raise SystemExit(f'حزمة مرفوضة: {problems[:5]}')
        table = json.loads(z.read('extension/names.json'))
        for stored, original in table:
            if z.read('extension/' + stored) != (EXT / original).read_bytes():
                raise SystemExit(f'محتوى لا يطابق الأصل: {original}')
        shipped = set(names)
        manifest = json.loads(z.read('extension/package.json'))
        required = [manifest['main'], 'restore.js', 'native.js'] + [f'bin/{p}/arab' for p in ('linux-x64', 'linux-arm64', 'darwin-x64', 'darwin-arm64')] + ['bin/win32-x64/arab.exe']
        missing = [r for r in required if 'extension/' + r.removeprefix('./') not in shipped]
        if missing:
            raise SystemExit(f'ملفات ناقصة: {missing}')
        print(f'سليمة: {len(names)} ملفاً، كلها ASCII بلا تكرار، و{len(table)} اسماً عربياً محفوظاً')

def main() -> None:
    version = json.loads((EXT / 'package.json').read_text(encoding='utf-8'))['version']
    out = ROOT / 'dist' / f'arab-lang-{version}.vsix'
    out.parent.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory() as tmp:
        work = pathlib.Path(tmp) / 'ext'
        stage(work)
        subprocess.run(['npx', '--yes', '@vscode/vsce@3.6.0', 'package', '--no-dependencies', '-o', str(out)], cwd=work, check=True)
    verify(out)
    print(out)

if __name__ == '__main__':
    if len(sys.argv) == 3 and sys.argv[1] == 'verify':
        verify(pathlib.Path(sys.argv[2]))
    else:
        main()
