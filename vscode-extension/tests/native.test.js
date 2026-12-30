'use strict';
// اختبار الوحدة الأصلية بمحاكاة واجهة VS Code وتشغيل المحرك الحقيقي
const test = require('node:test');
const assert = require('node:assert');
const fs = require('fs');
const os = require('os');
const path = require('path');
const Module = require('module');

const tasks = [], commands = {}, providers = {}, settings = {};
const stub = {
    workspace: { isTrusted: true, getConfiguration: () => ({ get: (k, d) => (k in settings ? settings[k] : d) }) },
    window: { showErrorMessage: m => { throw new Error(m); } },
    commands: { registerCommand: (id, f) => (commands[id] = f) },
    languages: { registerDocumentFormattingEditProvider: (_, p) => (providers.format = p) },
    debug: { registerDebugAdapterDescriptorFactory: (_, f) => (providers.dap = f), registerDebugConfigurationProvider: (_, p) => (providers.config = p) },
    tasks: { executeTask: async t => tasks.push(t) },
    Task: class { constructor(def, scope, name, source, execution) { Object.assign(this, { def, name, execution }); } },
    ProcessExecution: class { constructor(process_, args, options) { Object.assign(this, { process: process_, args, options }); } },
    DebugAdapterExecutable: class { constructor(command, args) { Object.assign(this, { command, args }); } },
    TaskScope: { Workspace: 2 }, TaskRevealKind: { Always: 1 },
    Range: class { constructor(a, b) { this.a = a; this.b = b; } }, TextEdit: { replace: (range, text) => ({ range, text }) }
};
const load = Module._load;
Module._load = function (request, ...rest) { return request === 'vscode' ? stub : load.call(this, request, ...rest); };

const native = require('../native');
native.register({ extensionPath: path.resolve(__dirname, '..'), subscriptions: [] });
const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'arab-native-'));
const doc = (name, text) => { const file = path.join(dir, name); fs.writeFileSync(file, text); return { uri: { fsPath: file }, getText: () => text, positionAt: n => n, isDirty: false }; };

test('المحرك المرفق موجود ويختاره الوضع التلقائي', () => {
    assert.ok(native.binary());
    assert.ok(native.useNative(doc('a.arab', 'استورد الملفات\nاطبع(1)\n')));
});
test('مكتبات Python تذهب للمحرك القديم', () => {
    assert.ok(!native.useNative(doc('b.arab', 'استورد numpy\n')));
    assert.ok(!native.useNative(doc('c.arab', 'س = نداء_خارجي(1)\n')));
    doc('w.arab', 'استورد pandas\n');
    assert.ok(!native.useNative(doc('d.arab', 'استورد w\n')));
    settings.engine = 'classic'; assert.ok(!native.useNative(doc('e.arab', 'اطبع(1)\n'))); delete settings.engine;
});
test('الفحص يعيد أخطاء الأنواع', async () => {
    const report = await native.check(doc('f.arab', 'س = "أ" - 1\n'));
    assert.strictEqual(report.أخطاء.length, 1);
});
test('التنسيق', async () => {
    const edits = await native.format(doc('g.arab', 'دالة ف():\n  أرجع 1\n'));
    assert.strictEqual(edits[0].text, 'دالة ف():\n    أرجع 1\n');
});
test('أوامر التشغيل والبناء والمنقح', async () => {
    const d = doc('h.arab', 'اطبع(1)\n');
    stub.window.activeTextEditor = { document: d };
    await commands['arab.native.run']();
    assert.deepStrictEqual(tasks.at(-1).execution.args, ['شغل', d.uri.fsPath]);
    await commands['arab.native.build']();
    assert.strictEqual(tasks.at(-1).execution.args[0], 'ابن');
    assert.deepStrictEqual(providers.dap.createDebugAdapterDescriptor().args, ['منقح']);
    assert.strictEqual(providers.config.resolveDebugConfiguration(null, {}).type, 'arab');
});
test('مساحة غير موثوقة لا تشغّل شيئاً', async () => {
    stub.workspace.isTrusted = false;
    const before = tasks.length;
    await assert.rejects(async () => { await commands['arab.native.run'](); await new Promise(r => setTimeout(r, 50)); throw new Error('لم يشغل'); });
    assert.strictEqual(tasks.length, before);
    assert.throws(() => providers.dap.createDebugAdapterDescriptor());
    stub.workspace.isTrusted = true;
});
