# خدمة قديمة بلغة Python: تقييم طلب قرض (مثال توضيحي)
import json, sys, http.server
class H(http.server.BaseHTTPRequestHandler):
    def log_message(self, *a): pass
    def reply(self, data):
        body = json.dumps(data, ensure_ascii=False).encode()
        self.send_response(200); self.send_header('Content-Length', str(len(body))); self.end_headers(); self.wfile.write(body)
    def do_GET(self): self.reply({'ok': True})
    def do_POST(self):
        d = json.loads(self.rfile.read(int(self.headers['Content-Length'])))
        self.reply({'مقبول': d['المبلغ'] <= d['الدخل'] * 10})
http.server.HTTPServer(('127.0.0.1', int(sys.argv[1])), H).serve_forever()
