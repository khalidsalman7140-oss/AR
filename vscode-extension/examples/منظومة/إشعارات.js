// خدمة إشعارات بلغة JavaScript (مثال توضيحي)
const sent = [];
require('http').createServer((req, res) => {
    let body = '';
    req.on('data', c => body += c);
    req.on('end', () => {
        if (req.method === 'POST') sent.push(JSON.parse(body));
        res.end(JSON.stringify(req.url === '/sent' ? sent : { ok: true }));
    });
}).listen(+process.argv[2], '127.0.0.1');
