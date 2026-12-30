/* ARAB 2: المحرك الأصلي المستقل (تشغيل، فحص، تنسيق، تنقيح، بناء، اختبار) */
const vscode = require('vscode');
const fs = require('fs');
const os = require('os');
const path = require('path');
const { execFile } = require('child_process');

const NATIVE_MODULES = ['الرياضيات', 'العشوائية', 'الزمن', 'الملفات', 'النصوص', 'جيسون', 'قواعد_البيانات', 'الشبكات', 'أحداث', 'توازي', 'جسر', 'أمان', 'عامل', 'مكتبة_الإحصاء'];
const EXTENSIONS = ['.arab', '.يمن', '.خالد'];
let root = __dirname;

function binary() {
    const custom = vscode.workspace.getConfiguration('arab').get('nativePath', '');
    if (custom) return fs.existsSync(custom) ? custom : null;
    const file = path.join(root, 'bin', `${process.platform}-${process.arch}`, process.platform === 'win32' ? 'arab.exe' : 'arab');
    if (!fs.existsSync(file)) return null;
    if (process.platform !== 'win32') { try { fs.chmodSync(file, 0o755); } catch (_) { /* قد يكون للقراءة فقط */ } }
    return file;
}

/* هل يستطيع ARAB 2 تشغيل الملف؟ مكتبات Python تبقى للمحرك القديم */
function supports(text, filePath, seen = new Set()) {
    if (/(^|[^\p{L}_])نداء_خارجي\s*\(/u.test(text)) return false;
    const dir = path.dirname(filePath);
    const imports = text.matchAll(/^[ \t]*(?:استورد(?:[ \t]+مكتبة)?|من)[ \t]+([\p{L}\p{M}\p{N}_]+)/gmu);
    for (const [, name] of imports) {
        if (NATIVE_MODULES.includes(name)) continue;
        const candidates = [dir, path.join(dir, 'حزم', name)].flatMap(d => EXTENSIONS.map(e => path.join(d, name + e)));
        const local = candidates.find(c => fs.existsSync(c));
        if (!local) return false;
        if (!seen.has(local)) { seen.add(local); if (!supports(fs.readFileSync(local, 'utf8'), local, seen)) return false; }
    }
    return true;
}

function useNative(document) {
    const mode = vscode.workspace.getConfiguration('arab', document.uri).get('engine', 'auto');
    if (mode === 'classic' || !binary()) return false;
    return mode === 'arab2' || supports(document.getText(), document.uri.fsPath);
}

function invoke(args, input, cwd) {
    return new Promise((resolve, reject) => {
        const exe = binary();
        if (!exe) return reject(new Error('محرك ARAB 2 غير متوفر لهذا النظام'));
        const child = execFile(exe, args, { cwd, timeout: 30000, maxBuffer: 8 * 1024 * 1024, encoding: 'utf8' },
            (error, stdout, stderr) => resolve({ code: error ? error.code : 0, stdout, stderr }));
        child.on('error', reject);
        child.stdin.on('error', () => {});
        child.stdin.end(input || '');
    });
}

/* تشخيص بصيغة المحرك القديم نفسها: {أخطاء, تحذيرات} */
async function check(document) {
    const result = await invoke(['افحص', '-'], document.getText(), path.dirname(document.uri.fsPath));
    return JSON.parse(result.stdout);
}

async function runTask(args, cwd, name) {
    if (!vscode.workspace.isTrusted) throw new Error('التشغيل يتطلب مساحة عمل موثوقة');
    const exe = binary();
    if (!exe) throw new Error('محرك ARAB 2 غير متوفر لهذا النظام');
    const task = new vscode.Task({ type: 'arab2', name }, vscode.TaskScope.Workspace, name, 'ARAB 2', new vscode.ProcessExecution(exe, args, { cwd }));
    task.presentationOptions = { reveal: vscode.TaskRevealKind.Always, focus: true, clear: true };
    await vscode.tasks.executeTask(task);
}

async function current(uri) {
    const document = uri ? await vscode.workspace.openTextDocument(uri) : vscode.window.activeTextEditor && vscode.window.activeTextEditor.document;
    if (!document || document.isUntitled) throw new Error('احفظ ملف عرب أولاً');
    if (document.isDirty) await document.save();
    return document;
}

async function run(document) {
    await runTask(['شغل', document.uri.fsPath], path.dirname(document.uri.fsPath), path.basename(document.uri.fsPath));
}

async function format(document) {
    const temp = path.join(os.tmpdir(), `arab-format-${process.pid}-${Date.now()}.arab`);
    fs.writeFileSync(temp, document.getText(), 'utf8');
    try {
        const result = await invoke(['نسق', temp]);
        if (result.code) return [];
        const text = fs.readFileSync(temp, 'utf8');
        if (text === document.getText()) return [];
        const all = new vscode.Range(document.positionAt(0), document.positionAt(document.getText().length));
        return [vscode.TextEdit.replace(all, text)];
    } finally { fs.rmSync(temp, { force: true }); }
}

function register(context) {
    root = context.extensionPath || __dirname;
    // مؤشر «عرب» في شريط الحالة عند فتح ملف عرب
    if (vscode.window.createStatusBarItem) {
        const status = vscode.window.createStatusBarItem(vscode.StatusBarAlignment.Right, 101);
        status.text = '$(play) عرب';
        status.tooltip = 'لغة عرب — تشغيل الملف';
        status.command = 'arab.run';
        const update = editor => { if (editor && ['arab', 'arab-intent'].includes(editor.document.languageId)) status.show(); else status.hide(); };
        context.subscriptions.push(status, vscode.window.onDidChangeActiveTextEditor(update));
        update(vscode.window.activeTextEditor);
    }
    const command = (id, action) => context.subscriptions.push(vscode.commands.registerCommand(id, uri => action(uri).catch(e => vscode.window.showErrorMessage(e.message))));
    const guide = () => vscode.commands.executeCommand('markdown.showPreview', vscode.Uri.file(path.join(root, 'docs', 'GUIDE_AR.md')));
    command('arab.languageGuide', async () => guide());
    // بعد التثبيت أو التحديث: إشعار بالإصدار مرة واحدة
    const version = require('./package.json').version;
    if (context.globalState && context.globalState.get('arab.seenVersion') !== version) {
        context.globalState.update('arab.seenVersion', version);
        Promise.resolve(vscode.window.showInformationMessage(`تم تثبيت لغة عرب ${version}`, 'افتح الدليل الكامل')).then(choice => { if (choice) guide(); });
    }
    command('arab.native.run', async uri => run(await current(uri)));
    command('arab.native.build', async uri => {
        const d = await current(uri); const file = d.uri.fsPath; const out = file.replace(/\.[^.\\/]+$/, '') + (process.platform === 'win32' ? '.exe' : '');
        if (out === file) throw new Error('تعذر تحديد اسم الناتج');
        await runTask(['ابن', file, out], path.dirname(file), 'بناء');
    });
    command('arab.native.intent', async uri => {
        const d = await current(uri); const file = d.uri.fsPath; const out = file.replace(/\.[^.\\/]+$/, '') + '-مشروع';
        await runTask(['نية', file, out], path.dirname(file), 'بناء من النية');
    });
    command('arab.native.system', async uri => {
        const d = await current(uri); await runTask(['منظومة', d.uri.fsPath], path.dirname(d.uri.fsPath), 'منظومة');
    });
    command('arab.native.mcp', async () => {
        const folder = vscode.workspace.workspaceFolders && vscode.workspace.workspaceFolders[0];
        if (!folder) throw new Error('افتح مجلداً أولاً');
        if (!vscode.workspace.isTrusted) throw new Error('يتطلب مساحة عمل موثوقة');
        const target = path.join(folder.uri.fsPath, '.vscode', 'mcp.json');
        const config = fs.existsSync(target) ? JSON.parse(fs.readFileSync(target, 'utf8')) : {};  // ملف تالف يُظهر خطأ ولا يُمحى
        config.servers = Object.assign({}, config.servers, { arab: { type: 'stdio', command: binary(), args: ['mcp'] } });
        fs.mkdirSync(path.dirname(target), { recursive: true });
        fs.writeFileSync(target, JSON.stringify(config, null, 2));
        await vscode.window.showInformationMessage('سُجّل خادم MCP الخاص بعرب في .vscode/mcp.json');
    });
    command('arab.native.test', async uri => { const d = await current(uri); await runTask(['اختبر', path.dirname(d.uri.fsPath)], path.dirname(d.uri.fsPath), 'اختبار'); });
    command('arab.native.debug', async uri => {
        const d = await current(uri);
        await vscode.debug.startDebugging(vscode.workspace.getWorkspaceFolder(d.uri), { type: 'arab', request: 'launch', name: 'تنقيح عرب', program: d.uri.fsPath });
    });
    context.subscriptions.push(
        vscode.languages.registerDocumentFormattingEditProvider({ language: 'arab' }, { provideDocumentFormattingEdits: format }),
        vscode.debug.registerDebugAdapterDescriptorFactory('arab', {
            createDebugAdapterDescriptor(session) {
                if (!vscode.workspace.isTrusted) throw new Error('التنقيح يتطلب مساحة عمل موثوقة');
                const exe = binary();
                if (!exe) throw new Error('محرك ARAB 2 غير متوفر لهذا النظام');
                const program = session && session.configuration.program;  // المسارات النسبية تُحل من مجلد البرنامج كما في التشغيل
                return new vscode.DebugAdapterExecutable(exe, ['منقح'], program ? { cwd: path.dirname(program) } : undefined);
            }
        }),
        vscode.debug.registerDebugConfigurationProvider('arab', {
            resolveDebugConfiguration(folder, config) {
                const editor = vscode.window.activeTextEditor;
                if (!config.type && editor) Object.assign(config, { type: 'arab', request: 'launch', name: 'تنقيح عرب', program: '${file}' });
                return config;
            }
        }));
}

module.exports = { register, binary, supports, useNative, check, run, format };
