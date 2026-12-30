#!/usr/bin/env python3
"""بطاقة لكل خدمة من السجل الفعلي (arab سجل) + نتائج العقد + الاختبارات التي تذكرها."""
import json, pathlib, subprocess, sys
ROOT = pathlib.Path(__file__).resolve().parents[1]
reg = json.loads(subprocess.run([str(ROOT / 'vscode-extension/bin/linux-x64/arab'), 'سجل'], capture_output=True, text=True, check=True).stdout)
contracts = {r['خدمة']: r['حالة'] for r in json.loads((ROOT / f"reports/{reg['الإصدار']}/contracts-detail.json").read_text(encoding='utf-8'))}
corpus = {p.name: p.read_text(encoding='utf-8', errors='ignore') for p in [*(ROOT / 'core/tests').rglob('*.py'), *(ROOT / 'core/tests').rglob('*.arab'), *(ROOT / 'core/apps').rglob('*.arab'), *(ROOT / 'core/lib').rglob('*.arab')] if p.name != 'contracts.py'}
needs = {'الملفات': ('ملفات', 'لا'), 'الشبكات': ('شبكة', 'لا للخادم المحلي؛ نعم للعناوين البعيدة'), 'قواعد_البيانات': ('قواعد', 'لا (SQLite مرفقة)'), 'أحداث': ('شبكة (عدا نم واجمع)', 'لا للمحلي'), 'توازي': ('توازي', 'لا'), 'جسر': ('جسر', 'لا؛ يلزم مترجم اللغة'), 'أمان': ('-', 'لا')}
rows, untested, total = [], [], 0
for module, functions in [('مدمجة', reg['مدمجة']), *reg['مكتبات'].items()]:
    rows.append(f"\n## {module}\n\nالصلاحية: {needs.get(module, ('-', 'لا'))[0]} — يحتاج إنترنت: {needs.get(module, ('-', 'لا'))[1]}\n\n| الخدمة | العقد (25 مدخلاً خاطئاً) | اختبارات سلوكية تستدعيها | الحالة |\n|---|---|---|---|")
    for f in functions:
        total += 1
        key = f if module == 'مدمجة' else f'{module}.{f}'
        used = sorted(n for n, t in corpus.items() if f'{f}(' in t or (module == 'جسر' and f"('{f}', " in t))
        state = 'مستقرة' if used else 'تجريبية'
        if not used: untested.append(key)
        verdict = {'سليم': 'اجتاز', 'توقف': 'اجتاز (توقف بمهلة)'}.get(contracts.get(key), contracts.get(key, 'لم يُفحص'))
        rows.append(f"| {f} | {verdict} | {'، '.join(used[:3]) or '—'} | {state} |")
head = f"# بطاقات الخدمات — {reg['الإصدار']}\n\nمولَّدة بـ `python3 tools/service_cards.py` من السجل الفعلي. «مستقرة» تعني اجتياز العقد ووجود اختبار أو مثال يستدعيها بالاسم (وليس إثباتاً لكل سلوكها). «تجريبية»: اجتازت العقد فقط.\n\nالمجموع: {total} خدمة، منها {len(untested)} تجريبية. محولات الجسر: {'، '.join(reg['محولات'])}."
(ROOT / 'SERVICES_AR.md').write_text(head + '\n' + '\n'.join(rows) + '\n', encoding='utf-8')
print(total, 'خدمة،', len(untested), 'تجريبية:', ' '.join(untested))
