// مضيف AUI 1.0 لجافاسكريبت: host.js <وحدة أو ملف.js>
'use strict';
const path = require('path');
const readline = require('readline');
const name = process.argv[2];
const project = process.argv[3] || '.';
const places = [path.resolve(project, '.arab/node'), path.resolve(project)];  // مكتبات المشروع ثم ما حوله
const target = require(/\.c?[jt]s$/.test(name) || name.startsWith('.') ? path.resolve(name) : require.resolve(name, { paths: [...places, __dirname] }));
const write = process.stdout.write.bind(process.stdout);
console.log = console.info = console.debug = console.warn = (...a) => process.stderr.write(a.join(' ') + '\n');
const refs = new Map(); let counter = 0;
const blocked = new Set(['__proto__', 'constructor', 'prototype']);
const plain = v => Object.getPrototypeOf(v) === Object.prototype || Object.getPrototypeOf(v) === null;
function decode(v) {
    if (Array.isArray(v)) return v.map(decode);
    if (!v || typeof v !== 'object') return v;
    if (v.$aui === 'int') return BigInt(v.v);
    if (v.$aui === 'decimal') return v.v;
    if (v.$aui === 'ref') return refs.get(v.id);
    if (v.$aui === 'map') return Object.fromEntries(v.v.map(([k, x]) => [k, decode(x)]));
    return Object.fromEntries(Object.entries(v).map(([k, x]) => [k, decode(x)]));
}
function encode(v, depth = 0) {
    if (depth > 100) throw new Error('بنية أعمق من الحد');
    if (v === undefined || v === null) return null;
    if (typeof v === 'bigint') return { $aui: 'int', v: String(v) };
    if (typeof v === 'number' && !Number.isFinite(v)) throw new Error('عدد غير محدود');
    if (typeof v !== 'object' && typeof v !== 'function') return v;
    if (Array.isArray(v)) return v.map(x => encode(x, depth + 1));
    if (typeof v === 'object' && plain(v)) {
        const out = Object.fromEntries(Object.entries(v).map(([k, x]) => [k, encode(x, depth + 1)]));
        return '$aui' in out ? { $aui: 'map', v: Object.entries(out) } : out;
    }
    refs.set(++counter, v);
    return { $aui: 'ref', id: counter, type: v.constructor ? v.constructor.name : 'object' };
}
function lookup(root, dotted) {
    let self = null, value = root;
    for (const part of dotted.split('.')) {
        if (blocked.has(part) || value === null || value === undefined || !(part in Object(value))) throw new Error('غير موجود: ' + dotted);
        self = value; value = value[part];
    }
    return [self, value];
}
async function invoke(root, dotted, args) {
    const [self, value] = lookup(root, dotted);
    return typeof value === 'function' ? await value.apply(self, args) : value;
}
async function dispatch(method, params) {
    if (method === 'aui.hello') return { protocol: '1.0', language: /\.ts$/.test(name) ? "typescript" : "javascript", version: process.version };
    if (method === 'rpc.list') return Object.keys(target).filter(k => typeof target[k] === 'function');
    if (method === 'aui.release') { refs.delete(params[0]); return null; }
    const object = method === 'aui.call' || method === 'aui.get' ? refs.get(params[0]) : target;
    if (object === undefined) throw new Error('مرجع مجهول');
    if (method === 'aui.call') return encode(await invoke(object, params[1], decode(params.slice(2))));
    if (method === 'aui.get') return encode(lookup(object, params[1])[1]);
    return encode(await invoke(target, method, decode(params)));
}
let queue = Promise.resolve();
readline.createInterface({ input: process.stdin }).on('line', line => {
    queue = queue.then(async () => {
        let request;
        try { request = JSON.parse(line); } catch (_) { return; }
        if (!request || request.id === undefined) return;
        const { id, method, params = [] } = request;
        try { write(JSON.stringify({ jsonrpc: '2.0', id, result: await dispatch(method, params) }) + '\n'); }
        catch (error) { write(JSON.stringify({ jsonrpc: '2.0', id, error: { code: -32000, message: `${error && error.name}: ${error && error.message}`, data: { type: error && error.name, stack: String(error && error.stack).slice(0, 4000) } } }) + '\n'); }
    });
});
