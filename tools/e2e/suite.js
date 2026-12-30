// يعمل داخل محرر حقيقي على الإضافة المثبتة من VSIX
const vscode = require('vscode');
const fs = require('fs');
const path = require('path');
const assert = require('assert');
const log = [];
const sleep = ms => new Promise(r => setTimeout(r, ms));
async function until(check, what, ms = 30000) {
    const end = Date.now() + ms;
    while (Date.now() < end) { const v = await check(); if (v) return v; await sleep(200); }
    throw new Error('انتهت المهلة: ' + what);
}
exports.run = async function () {
    const report = process.env.E2E_REPORT;
    const dir = vscode.workspace.workspaceFolders[0].uri.fsPath;
    const file = (n, t) => { const p = path.join(dir, n); fs.writeFileSync(p, t); return vscode.Uri.file(p); };
    const open = async u => { const d = await vscode.workspace.openTextDocument(u); await vscode.window.showTextDocument(d); return d; };
    let failed = 0;
    const test = async (name, fn) => {
        try { await fn(); log.push('PASS ' + name); } catch (e) { failed++; log.push('FAIL ' + name + ': ' + (e.stack || e)); }
        fs.writeFileSync(report, log.join('\n') + '\n');
    };
    const ext = vscode.extensions.getExtension('PythonArabic.arab-lang-pythonarabic');
    await test('مثبتة وتتفعّل', async () => { assert.ok(ext, 'غير مثبتة'); await ext.activate(); assert.ok(ext.isActive); });
    await test('الأسماء العربية استُعيدت', async () => {
        const table = JSON.parse(fs.readFileSync(path.join(ext.extensionPath, 'names.json'), 'utf8'));
        assert.ok(table.length >= 25);
        for (const [, original] of table) assert.ok(fs.existsSync(path.join(ext.extensionPath, original)), original);
    });
    await test('اسم اللغة «عرب» وأيقونتها', async () => {
        for (const l of ext.packageJSON.contributes.languages) assert.ok(fs.existsSync(path.join(ext.extensionPath, l.icon.light)), l.id);
        assert.strictEqual(ext.packageJSON.contributes.languages[0].aliases[0], 'عرب');
        assert.ok((await vscode.languages.getLanguages()).includes('arab'));
    });
    await test('الدليل الكامل والإصدار', async () => {
        assert.strictEqual(ext.packageJSON.version, '2.4.0');
        const g = fs.readFileSync(path.join(ext.extensionPath, 'docs', 'GUIDE_AR.md'), 'utf8');
        assert.ok(g.includes('الجسر') && g.length > 8000);
        await vscode.commands.executeCommand('arab.languageGuide');
    });
    await test('الأوامر مسجلة', async () => {
        const all = await vscode.commands.getCommands(true);
        for (const c of ext.packageJSON.contributes.commands) assert.ok(all.includes(c.command), c.command);
    });
    await test('لغة arab والتشخيص', async () => {
        const d = await open(file('خطأ.arab', 'س = "أ" - 1\n'));
        assert.strictEqual(d.languageId, 'arab');
        const found = await until(() => { const x = vscode.languages.getDiagnostics(d.uri); return x.length && x; }, 'تشخيص');
        assert.ok(found[0].message.includes('غير صالحة'), found[0].message);
    });
    await test('التنسيق', async () => {
        const d = await open(file('تنسيق.arab', 'دالة ف():\n  أرجع 1\n'));
        const edits = await vscode.commands.executeCommand('vscode.executeFormatDocumentProvider', d.uri, { tabSize: 4, insertSpaces: true });
        assert.ok(edits && edits.length, 'لا تعديلات');
        const w = new vscode.WorkspaceEdit(); w.set(d.uri, edits); await vscode.workspace.applyEdit(w);
        assert.strictEqual(d.getText(), 'دالة ف():\n    أرجع 1\n');
        await d.save();
    });
    const out = n => path.join(dir, n);
    const program = n => `استورد الملفات\nاستورد قواعد_البيانات باسم ق\nد = ق.اتصل(":memory:")\nالملفات.اكتب("${n}", د.استعلم("select 6*7 as n")[0]["n"])\n`;
    await test('زر التشغيل بمحرك ARAB 2 (مع SQLite المرفقة)', async () => {
        await open(file('تشغيل.arab', program('ran.txt')));
        await vscode.commands.executeCommand('arab.run');
        await until(() => fs.existsSync(out('ran.txt')) && fs.readFileSync(out('ran.txt'), 'utf8') === '42', 'ملف الناتج');
    });
    await test('المحرك القديم لمكتبات Python', async () => {
        await open(file('قديم.arab', 'استورد بايثون\nاستورد الملفات\nالملفات.اكتب("old.txt", "قديم")\n'));
        await vscode.commands.executeCommand('arab.run');
        await until(() => fs.existsSync(out('old.txt')), 'ناتج المحرك القديم', 45000);
    });
    await test('التنقيح: نقطة توقف ومتغيرات وخطوة ومتابعة', async () => {
        const uri = file('تنقيح.arab', 'استورد الملفات\nأ = 40\nب = أ + 2\nالملفات.اكتب("dbg.txt", ب)\n');
        await open(uri);
        const events = [];
        const tracker = vscode.debug.registerDebugAdapterTrackerFactory('arab', { createDebugAdapterTracker: () => ({ onDidSendMessage: m => events.push(m) }) });
        vscode.debug.addBreakpoints([new vscode.SourceBreakpoint(new vscode.Location(uri, new vscode.Position(3, 0)))]);
        assert.ok(await vscode.debug.startDebugging(vscode.workspace.workspaceFolders[0], { type: 'arab', request: 'launch', name: 't', program: uri.fsPath }));
        await until(() => events.some(m => m.event === 'stopped' && m.body.reason === 'breakpoint'), 'التوقف');
        const session = await until(() => vscode.debug.activeDebugSession, 'الجلسة');
        const stack = await session.customRequest('stackTrace', { threadId: 1 });
        assert.strictEqual(stack.stackFrames[0].line, 4);
        const vars = await session.customRequest('variables', { variablesReference: 2 });
        assert.strictEqual(vars.variables.find(v => v.name === 'ب').value, '42');
        await session.customRequest('continue', { threadId: 1 });
        await until(() => fs.existsSync(out('dbg.txt')), 'اكتمال البرنامج');
        await vscode.debug.stopDebugging(); tracker.dispose();
    });
    await test('بناء ملف تنفيذي', async () => {
        await open(file('app.arab', 'اطبع("ok")\n'));
        await vscode.commands.executeCommand('arab.native.build');
        await until(() => fs.existsSync(out('app')) && fs.statSync(out('app')).size > 100000, 'الملف التنفيذي');
        await sleep(1000);
        assert.strictEqual(require('child_process').execFileSync(out('app'), { encoding: 'utf8' }), 'ok\n');
    });
    await test('البناء من النية بأمر المحرر', async () => {
        await open(file('متجر.نية', fs.readFileSync(path.join(ext.extensionPath, 'examples', 'متجر.نية'), 'utf8')));
        await vscode.commands.executeCommand('arab.native.intent');
        await until(() => ['رئيسي.arab', 'مخطط.arab', 'واجهة.html', 'قواعد.arab', 'اختبار_المشروع.arab'].every(n => fs.existsSync(path.join(dir, 'متجر-مشروع', n))), 'ملفات المشروع');
    });
    await test('الجسر: استدعاء Python وJavaScript بزر التشغيل', async () => {
        await open(file('جسر.arab', 'استورد جسر\nاستورد الملفات\nب = جسر.بايثون("math")\nج = جسر.جافاسكريبت("path")\nالملفات.اكتب("bridge.txt", م"{ب.استدع(\'sqrt\', 16)} {ج.استدع(\'basename\', \'/a/x.y\')}")\n'));
        await vscode.commands.executeCommand('arab.run');
        await until(() => fs.existsSync(out('bridge.txt')) && fs.readFileSync(out('bridge.txt'), 'utf8') === '4.0 x.y', 'ناتج الجسر');
    });
    await test('تسجيل خادم MCP', async () => {
        vscode.commands.executeCommand('arab.native.mcp');
        await until(() => fs.existsSync(path.join(dir, '.vscode', 'mcp.json')), 'mcp.json');
        const c = JSON.parse(fs.readFileSync(path.join(dir, '.vscode', 'mcp.json'), 'utf8'));
        const r = require('child_process').execFileSync(c.servers.arab.command, c.servers.arab.args, { input: '{"jsonrpc":"2.0","id":1,"method":"tools/list"}\n', encoding: 'utf8' });
        assert.ok(r.includes('arab_check'));
    });
    await test('الجسر: بناء Java وGo من المحرر', async () => {
        fs.writeFileSync(path.join(dir, 'Calc.java'), 'public class Calc { public static int twice(int x) { return x * 2; } }\n');
        fs.writeFileSync(path.join(dir, 'calc.go'), 'package main\nvar Exports = map[string]any{"add": func(a, b int) int { return a + b }}\n');
        await open(file('لغات.arab', 'استورد جسر\nاستورد الملفات\nالملفات.اكتب("langs.txt", م"{جسر.ملف(\'Calc.java\').استدع(\'twice\', 21)} {جسر.ملف(\'calc.go\').استدع(\'add\', 2, 3)}")\n'));
        await vscode.commands.executeCommand('arab.run');
        await until(() => fs.existsSync(out('langs.txt')) && fs.readFileSync(out('langs.txt'), 'utf8') === '42 5', 'ناتج اللغتين', 180000);
    });
    fs.writeFileSync(report, log.join('\n') + `\nDONE failed=${failed}\n`);
    if (failed) throw new Error(failed + ' فشل');
};
