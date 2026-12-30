/* متجر VS Code لا يقبل أسماء ملفات غير لاتينية داخل VSIX (تصير "?" فتتصادم).
   لذا تُشحن بأسماء ASCII ويُستعاد الاسم العربي هنا عند أول تفعيل. */
const fs = require('fs');
const path = require('path');

function restore(root) {
    const table = path.join(root, 'names.json');
    if (!fs.existsSync(table)) return 0;  // نسخة المصدر: الأسماء أصلية
    let restored = 0;
    for (const [stored, original] of JSON.parse(fs.readFileSync(table, 'utf8'))) {
        const source = path.resolve(root, stored), target = path.resolve(root, original);
        if (!source.startsWith(root + path.sep) || !target.startsWith(root + path.sep)) throw new Error('مسار غير آمن في names.json');
        if (fs.existsSync(target) && fs.statSync(target).size === fs.statSync(source).size) continue;
        fs.mkdirSync(path.dirname(target), { recursive: true });
        const temp = `${target}.${process.pid}.tmp`;  // آمن مع نافذتين تفعّلان معاً
        fs.copyFileSync(source, temp);
        try { fs.renameSync(temp, target); } catch (error) { fs.rmSync(temp, { force: true }); if (!fs.existsSync(target)) throw error; }
        restored++;
    }
    return restored;
}
module.exports = { restore };
