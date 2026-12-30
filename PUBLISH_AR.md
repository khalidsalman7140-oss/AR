# النشر: 2.4.0

## أ. GitHub
فك `ARAB-2.4.0-github.zip` (فيه مستودع git بتاريخ واحد)، وأنشئ مستودعاً فارغاً، ثم:

    cd ARAB
    git remote add origin https://github.com/<حسابك>/<المستودع>.git
    git push -u origin main

إن كان لديك مستودع قائم بتاريخ، انسخ الملفات فوق نسختك المحلية ثم `git add -A && git commit` ولا تستعمل `--force`.
بعد الرفع افتح تبويب **Actions** وانتظر نجاح البناء والتحقق على Windows وmacOS وLinux ARM والحاويات النظيفة. **لا تنشر الإضافة قبل نجاحه.**

## ب. متجر VS Code
1. جرّب محلياً: `code --install-extension arab-lang-2.4.0.vsix`، وشغّل برنامجاً قديماً من برامجك.
2. https://marketplace.visualstudio.com/manage ← الناشر `PythonArabic` ← الإضافة ← Update ← ارفع الملف.

هذه نسخة **عادية**: ستصل تلقائياً إلى كل مستخدمي 1.x. البرامج التي لا تستعمل مكتبات Python ستعمل بالمحرك الجديد (أعداد 64 بت، و`خارجي`). من أراد القديم: `"arab.engine": "classic"`.

لا يثبت قبول المتجر إلا بالرفع. إن رفض فانسخ نص الخطأ كاملاً. لا تضع رمز الوصول في المستودع.
