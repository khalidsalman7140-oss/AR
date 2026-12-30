// ARAB 2 — TLS عبر OpenSSL 3 (تُحمَّل وقت التشغيل). التحقق من الشهادة واسم المضيف إلزامي في العميل.
#pragma once
#include "platform.hpp"
#include "runtime.hpp"

namespace arab {
struct OpenSSL {
    void* (*client_method)(); void* (*server_method)(); void* (*ctx_new)(void*); void (*ctx_free)(void*);
    int (*default_paths)(void*); int (*load_ca)(void*, const char*, const char*); void (*set_verify)(void*, int, void*);
    long (*ctx_ctrl)(void*, int, long, void*); int (*use_cert)(void*, const char*); int (*use_key)(void*, const char*, int); int (*check_key)(void*);
    void* (*ssl_new)(void*); void (*ssl_free)(void*); int (*set_fd)(void*, int); long (*ssl_ctrl)(void*, int, long, void*);
    int (*set_host)(void*, const char*); int (*connect)(void*); int (*accept)(void*); int (*read)(void*, void*, int); int (*write)(void*, const void*, int);
    int (*shutdown)(void*); long (*verify_result)(void*);
#ifdef _WIN32
    void* (*cert_store)(void*); void* (*d2i_x509)(void*, const unsigned char**, long); int (*store_add)(void*, void*); void (*x509_free)(void*);
#endif
    static OpenSSL& get() { static OpenSSL o = load(); return o; }
    static OpenSSL load() {
        OpenSSL o; void* h = os::openLibrary({"libssl-3-x64.dll", "libssl.so.3", "libssl.3.dylib", "/opt/homebrew/opt/openssl@3/lib/libssl.3.dylib", "/usr/local/opt/openssl@3/lib/libssl.3.dylib"});
        if (!h) fail("مكتبة OpenSSL 3 غير مثبتة على هذا النظام");
        auto f = [&](auto& p, const char* n) { p = reinterpret_cast<std::decay_t<decltype(p)>>(os::symbol(h, n)); if (!p) fail(string("دالة OpenSSL مفقودة: ") + n); };
#ifdef _WIN32
        f(o.cert_store, "SSL_CTX_get_cert_store");
        { void* c = os::openLibrary({"libcrypto-3-x64.dll"}); if (!c) fail("libcrypto مفقودة");
          o.d2i_x509 = reinterpret_cast<decltype(o.d2i_x509)>(os::symbol(c, "d2i_X509")); o.store_add = reinterpret_cast<decltype(o.store_add)>(os::symbol(c, "X509_STORE_add_cert")); o.x509_free = reinterpret_cast<decltype(o.x509_free)>(os::symbol(c, "X509_free")); }
#endif
        f(o.client_method, "TLS_client_method"); f(o.server_method, "TLS_server_method"); f(o.ctx_new, "SSL_CTX_new"); f(o.ctx_free, "SSL_CTX_free");
        f(o.default_paths, "SSL_CTX_set_default_verify_paths"); f(o.load_ca, "SSL_CTX_load_verify_locations"); f(o.set_verify, "SSL_CTX_set_verify");
        f(o.ctx_ctrl, "SSL_CTX_ctrl"); f(o.use_cert, "SSL_CTX_use_certificate_chain_file"); f(o.use_key, "SSL_CTX_use_PrivateKey_file"); f(o.check_key, "SSL_CTX_check_private_key");
        f(o.ssl_new, "SSL_new"); f(o.ssl_free, "SSL_free"); f(o.set_fd, "SSL_set_fd"); f(o.ssl_ctrl, "SSL_ctrl"); f(o.set_host, "SSL_set1_host");
        f(o.connect, "SSL_connect"); f(o.accept, "SSL_accept"); f(o.read, "SSL_read"); f(o.write, "SSL_write"); f(o.shutdown, "SSL_shutdown"); f(o.verify_result, "SSL_get_verify_result");
        return o;
    }
};
struct TlsContext {
    void* ctx = nullptr;
    ~TlsContext() { if (ctx) OpenSSL::get().ctx_free(ctx); }
    void init(bool server) {
        auto& s = OpenSSL::get(); ctx = s.ctx_new(server ? s.server_method() : s.client_method()); if (!ctx) fail("تعذر إنشاء سياق TLS");
        s.ctx_ctrl(ctx, 123 /*SET_MIN_PROTO_VERSION*/, 0x0303 /*TLS 1.2*/, nullptr);
    }
    void client() {
        init(false); auto& s = OpenSSL::get(); s.set_verify(ctx, 1 /*PEER*/, nullptr); s.default_paths(ctx);
#ifdef _WIN32
        if (HCERTSTORE store = CertOpenSystemStoreW(0, L"ROOT")) {  // شهادات الجذر الموثوقة في Windows
            void* target = s.cert_store(ctx);
            for (PCCERT_CONTEXT c = nullptr; (c = CertEnumCertificatesInStore(store, c));) { const unsigned char* der = c->pbCertEncoded; if (void* x = s.d2i_x509(nullptr, &der, c->cbCertEncoded)) { s.store_add(target, x); s.x509_free(x); } }
            CertCloseStore(store, 0);
        }
#endif
        string ca = os::env("ARAB_CA_FILE"); if (!ca.empty()) if (!s.load_ca(ctx, ca.c_str(), nullptr)) fail("تعذر تحميل ARAB_CA_FILE");
    }
    void server(const string& cert, const string& key) {
        init(true); auto& s = OpenSSL::get();
        if (s.use_cert(ctx, cert.c_str()) != 1 || s.use_key(ctx, key.c_str(), 1 /*PEM*/) != 1 || s.check_key(ctx) != 1) fail("شهادة أو مفتاح TLS غير صالح");
    }
};
// اتصال عادي أو مشفر
struct Stream {
    int fd = -1; void* ssl = nullptr;
    ~Stream() { if (ssl) { OpenSSL::get().shutdown(ssl); OpenSSL::get().ssl_free(ssl); } if (fd >= 0) os::closeSocket(fd); }
    void attach(TlsContext& c, const string* host) {
        auto& s = OpenSSL::get(); ssl = s.ssl_new(c.ctx); if (!ssl || !s.set_fd(ssl, fd)) fail("تعذر بدء TLS");
        if (host) {
            s.ssl_ctrl(ssl, 55 /*SNI*/, 0, (void*)host->c_str()); if (!s.set_host(ssl, host->c_str())) fail("اسم مضيف غير صالح");
            if (s.connect(ssl) != 1 || s.verify_result(ssl) != 0) fail("فشل التحقق من شهادة TLS للمضيف " + *host);
        }
    }
};
}
