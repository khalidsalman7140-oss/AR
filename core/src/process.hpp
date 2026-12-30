// ARAB 2 — العمليات الفرعية بأنابيب (POSIX و Windows)
#pragma once
#include "platform.hpp"
#include <cstdio>
#include <thread>
#ifndef _WIN32
#include <csignal>
#include <cstdlib>
#include <cstring>
#include <sys/wait.h>
#include <langinfo.h>
#include <locale.h>
#ifdef __APPLE__
#include <xlocale.h>
#define UTF8_LOCALE "en_US.UTF-8"
#else
#define UTF8_LOCALE "C.UTF-8"
#endif
#endif

namespace arab { namespace os {
struct Process {
    string buffer;
#ifdef _WIN32
    HANDLE proc = nullptr, in = nullptr, out = nullptr; DWORD code = 0;
    static string quote(const string& a) {
        if (!a.empty() && a.find_first_of(" \t\"") == string::npos) return a;
        string r = "\""; size_t slashes = 0;
        for (char c : a) { if (c == '\\') { ++slashes; continue; } if (c == '"') r.append(slashes * 2 + 1, '\\'); else r.append(slashes, '\\'); slashes = 0; r += c; }
        r.append(slashes * 2, '\\'); return r + "\"";
    }
    // log فارغ: أنابيب للمحادثة؛ وإلا يُكتب الخرج في الملف
    bool start(const std::vector<string>& args, const string& cwd, const string& log) {
        SECURITY_ATTRIBUTES sa{sizeof sa, nullptr, TRUE}; HANDLE inR = nullptr, outW = nullptr, errW = nullptr;
        auto nul = [&](DWORD access) { return CreateFileW(L"NUL", access, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_EXISTING, 0, nullptr); };
        HANDLE errR = nullptr;  // سجلات العامل تمر بأنبوب خاص: وراثة مقبض stderr تفشل حين يكون ملفاً أو مغلقاً
        if (log.empty()) { if (!CreatePipe(&errR, &errW, &sa, 0)) return false; SetHandleInformation(errR, HANDLE_FLAG_INHERIT, 0); }
        if (log.empty()) { if (!CreatePipe(&inR, &in, &sa, 0) || !CreatePipe(&out, &outW, &sa, 0)) return false; SetHandleInformation(in, HANDLE_FLAG_INHERIT, 0); SetHandleInformation(out, HANDLE_FLAG_INHERIT, 0); }
        else { outW = errW = CreateFileW(std::filesystem::u8path(log).wstring().c_str(), FILE_APPEND_DATA, FILE_SHARE_READ, &sa, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr); if (outW == INVALID_HANDLE_VALUE) return false; inR = nul(GENERIC_READ); }
        string line; for (auto& a : args) line += (line.empty() ? "" : " ") + quote(a);
        std::wstring w = std::filesystem::u8path(line).wstring(), dir = std::filesystem::u8path(cwd.empty() ? "." : cwd).wstring();
        STARTUPINFOW si{}; si.cb = sizeof si; si.dwFlags = STARTF_USESTDHANDLES; si.hStdInput = inR; si.hStdOutput = outW; si.hStdError = errW; PROCESS_INFORMATION pi{};
        BOOL ok = CreateProcessW(nullptr, &w[0], nullptr, nullptr, TRUE, 0, nullptr, dir.c_str(), &si, &pi);
        if (inR) CloseHandle(inR); CloseHandle(outW); if (log.empty()) CloseHandle(errW);
        if (errR) std::thread([errR] { char b[4096]; DWORD n = 0; while (ReadFile(errR, b, sizeof b, &n, nullptr) && n) { std::fwrite(b, 1, n, stderr); std::fflush(stderr); } CloseHandle(errR); }).detach();
        if (!ok) return false; proc = pi.hProcess; CloseHandle(pi.hThread); return true;
    }
    bool write(const string& s) { DWORD n = 0; return in && WriteFile(in, s.data(), (DWORD)s.size(), &n, nullptr) && n == s.size(); }
    int fill(int ms) {  // 1 وصلت بيانات، 0 مهلة، -1 أُغلق
        for (int waited = 0;; waited += 5) {
            DWORD avail = 0; if (!out || !PeekNamedPipe(out, nullptr, 0, nullptr, &avail, nullptr)) return -1;
            if (avail) { char b[8192]; DWORD n = 0; if (!ReadFile(out, b, avail < sizeof b ? avail : sizeof b, &n, nullptr) || !n) return -1; buffer.append(b, n); return 1; }
            if (waited >= ms) return 0; Sleep(5);
        }
    }
    bool alive() { return proc && GetExitCodeProcess(proc, &code) && code == STILL_ACTIVE; }
    int exitCode() { alive(); return (int)code; }
    void closeInput() { if (in) CloseHandle(in); in = nullptr; }
    void stop() { closeInput(); if (proc) { if (WaitForSingleObject(proc, 300) == WAIT_TIMEOUT) { TerminateProcess(proc, 1); WaitForSingleObject(proc, 2000); } alive(); CloseHandle(proc); proc = nullptr; } if (out) CloseHandle(out); out = nullptr; }
#else
    pid_t pid = -1; int in = -1, out = -1, status = 0; bool done = false;
    bool start(const std::vector<string>& args, const string& cwd, const string& log) {
        int a[2] = {-1, -1}, b[2] = {-1, -1}, check[2];
        if (log.empty() && (pipe(a) || pipe(b))) return false;
        if (pipe(check)) return false;
        fcntl(check[1], F_SETFD, FD_CLOEXEC);
        std::vector<char*> argv; for (auto& s : args) argv.push_back(const_cast<char*>(s.c_str())); argv.push_back(nullptr);
        // أدوات مثل javac تتلف المسارات العربية ما لم تكن لغة النظام UTF-8 *ومثبتة فعلاً*
        // (VS Code يضبط en_US.UTF-8 ولو لم تكن موجودة). يُفحص قبل fork.
        // تُحمَّل كل فئات اللغة كما ستفعل الأداة: فئة واحدة غير مثبتة تُفشلها كلها
        bool fixLocale = true;
        if (locale_t loaded = newlocale(LC_ALL_MASK, "", (locale_t)0)) { fixLocale = strcmp(nl_langinfo_l(CODESET, loaded), "UTF-8") != 0; freelocale(loaded); }
        pid = fork(); if (pid < 0) return false;
        if (!pid) {
            if (log.empty()) { dup2(a[0], 0); dup2(b[1], 1); close(a[0]); close(a[1]); close(b[0]); close(b[1]); }
            else { int f = ::open(log.c_str(), O_WRONLY | O_CREAT | O_APPEND, 0644); int z = ::open("/dev/null", O_RDONLY); dup2(z, 0); dup2(f, 1); dup2(f, 2); setpgid(0, 0); }
            if (fixLocale) setenv("LC_ALL", UTF8_LOCALE, 1);
            signal(SIGPIPE, SIG_DFL);
            for (int fd = 3; fd < 1024; ++fd) if (fd != check[1]) close(fd);  // لا يرث العامل مقابس البرنامج وملفاته
            if (cwd.empty() || !chdir(cwd.c_str())) execvp(argv[0], argv.data());
            char e = 1; if (::write(check[1], &e, 1)) {} _exit(127);
        }
        close(check[1]); char e; bool failed = ::read(check[0], &e, 1) == 1; close(check[0]);
        if (log.empty()) { close(a[0]); close(b[1]); in = a[1]; out = b[0]; fcntl(in, F_SETFD, FD_CLOEXEC); fcntl(out, F_SETFD, FD_CLOEXEC); }
        if (failed) { stop(); return false; }
        return true;
    }
    bool write(const string& s) { size_t n = 0; while (n < s.size()) { auto k = ::write(in, s.data() + n, s.size() - n); if (k <= 0) return false; n += k; } return true; }
    int fill(int ms) { pollfd p{out, POLLIN, 0}; int r = ::poll(&p, 1, ms); if (r <= 0) return 0; char b[8192]; auto n = ::read(out, b, sizeof b); if (n <= 0) return -1; buffer.append(b, n); return 1; }
    bool alive() { if (pid < 0 || done) return false; if (waitpid(pid, &status, WNOHANG) == pid) done = true; return !done; }
    int exitCode() { alive(); return WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status); }
    void closeInput() { if (in >= 0) close(in); in = -1; }
    void stop() {
        closeInput();
        if (alive()) { for (int i = 0; i < 30 && alive(); ++i) usleep(10000); }
        if (alive()) { kill(-pid, SIGTERM); kill(pid, SIGTERM); for (int i = 0; i < 100 && alive(); ++i) usleep(10000); }
        if (alive()) { kill(-pid, SIGKILL); kill(pid, SIGKILL); waitpid(pid, &status, 0); done = true; }
        if (out >= 0) close(out); out = -1;
    }
#endif
    // سطر كامل خلال المهلة
    int readLine(string& line, int timeoutMs, size_t limit = 16u << 20) {
        auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
        for (;;) {
            auto at = buffer.find('\n'); if (at != string::npos) { line = buffer.substr(0, at); buffer.erase(0, at + 1); if (!line.empty() && line.back() == '\r') line.pop_back(); return 1; }
            if (buffer.size() > limit) return -1;
            auto left = std::chrono::duration_cast<std::chrono::milliseconds>(end - std::chrono::steady_clock::now()).count();
            if (left <= 0) return 0;
            if (fill((int)std::min<long long>(left, 200)) < 0) return -1;
        }
    }
    ~Process() { stop(); }
    Process() = default; Process(const Process&) = delete;
};
inline void randomBytes(unsigned char* p, size_t n);
}}
#ifdef _WIN32
extern "C" BOOLEAN WINAPI SystemFunction036(PVOID, ULONG);
inline void arab::os::randomBytes(unsigned char* p, size_t n) { if (!SystemFunction036(p, (ULONG)n)) throw std::runtime_error("تعذر توليد أرقام عشوائية آمنة"); }
#else
#include <cstdio>
inline void arab::os::randomBytes(unsigned char* p, size_t n) { FILE* f = std::fopen("/dev/urandom", "rb"); bool ok = f && std::fread(p, 1, n, f) == n; if (f) std::fclose(f); if (!ok) throw std::runtime_error("تعذر توليد أرقام عشوائية آمنة"); }
#endif
