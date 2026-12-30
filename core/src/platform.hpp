// ARAB 2 — طبقة المنصة: Linux و macOS و Windows
#pragma once
#ifdef _WIN32
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <shellapi.h>
#include <wincrypt.h>
#include <fcntl.h>
#include <io.h>
#else
#include <arpa/inet.h>
#include <dlfcn.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
#ifdef __APPLE__
#include <mach-o/dyld.h>
#endif
#endif
#include <cerrno>
#include <ctime>
#include <filesystem>
#include <chrono>
#include <string>
#include <vector>
#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0
#endif

namespace arab { namespace os {
using std::string;
#ifdef _WIN32
using PollFd = WSAPOLLFD;
inline string narrow(const wchar_t* w) { int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr); if (n <= 1) return ""; string s(n - 1, 0); WideCharToMultiByte(CP_UTF8, 0, w, -1, &s[0], n, nullptr, nullptr); return s; }
inline void startup() {
    static bool once = [] { WSADATA d; WSAStartup(MAKEWORD(2, 2), &d); SetConsoleOutputCP(CP_UTF8); SetConsoleCP(CP_UTF8);
        _setmode(_fileno(stdin), _O_BINARY); _setmode(_fileno(stdout), _O_BINARY); _setmode(_fileno(stderr), _O_BINARY); return true; }(); (void)once;
}
inline std::vector<string> arguments(int, char**) { int n = 0; wchar_t** w = CommandLineToArgvW(GetCommandLineW(), &n); std::vector<string> r; for (int i = 1; i < n; ++i) r.push_back(narrow(w[i])); LocalFree(w); return r; }
inline string env(const char* name) { wchar_t wn[128]; MultiByteToWideChar(CP_UTF8, 0, name, -1, wn, 128); const wchar_t* v = _wgetenv(wn); return v ? narrow(v) : ""; }
inline string selfPath() { wchar_t b[32768]; DWORD n = GetModuleFileNameW(nullptr, b, 32768); return n ? narrow(b) : ""; }
inline int closeSocket(int fd) { return ::closesocket((SOCKET)fd); }
inline bool wouldBlock() { int e = WSAGetLastError(); return e == WSAEWOULDBLOCK || e == WSAEINPROGRESS; }
inline void nonblocking(int fd) { u_long on = 1; ioctlsocket((SOCKET)fd, FIONBIO, &on); }
inline int pollFds(PollFd* f, size_t n, int ms) { if (!n) { Sleep(ms < 0 ? 0 : (DWORD)ms); return 0; } return WSAPoll(f, (ULONG)n, ms); }
inline void socketTimeouts(int fd, int sec) { DWORD ms = sec * 1000; setsockopt((SOCKET)fd, SOL_SOCKET, SO_RCVTIMEO, (const char*)&ms, sizeof ms); setsockopt((SOCKET)fd, SOL_SOCKET, SO_SNDTIMEO, (const char*)&ms, sizeof ms); }
inline void reuseAddress(int) {}  // في Windows يسمح SO_REUSEADDR باختطاف المنفذ
inline int socketError(int fd) { int e = 0; int n = sizeof e; getsockopt((SOCKET)fd, SOL_SOCKET, SO_ERROR, (char*)&e, &n); return e; }
inline void* openLibrary(std::initializer_list<const char*> names) {
    string dir = selfPath(); dir = dir.substr(0, dir.find_last_of("\\/") + 1);
    for (auto n : names) { std::wstring w = std::filesystem::u8path(dir + n).wstring(); if (HMODULE h = LoadLibraryExW(w.c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH)) return (void*)h;
        if (HMODULE h = LoadLibraryExA(n, nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32)) return (void*)h; }  // لا يُبحث في مجلد العمل
    return nullptr;
}
inline void* symbol(void* h, const char* n) { return reinterpret_cast<void*>(GetProcAddress((HMODULE)h, n)); }
inline void localTime(std::time_t t, std::tm& out) { localtime_s(&out, &t); }
#else
using PollFd = pollfd;
inline void startup() {}
inline std::vector<string> arguments(int argc, char** argv) { return {argv + 1, argv + argc}; }
inline string env(const char* name) { const char* v = std::getenv(name); return v ? v : ""; }
inline string selfPath() {
#ifdef __APPLE__
    char b[4096]; uint32_t n = sizeof b; return _NSGetExecutablePath(b, &n) ? "" : string(b);
#else
    std::error_code e; auto p = std::filesystem::read_symlink("/proc/self/exe", e); return e ? "" : p.string();
#endif
}
inline int closeSocket(int fd) { return ::close(fd); }
inline bool wouldBlock() { return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINPROGRESS; }
inline void nonblocking(int fd) { fcntl(fd, F_SETFL, fcntl(fd, F_GETFL, 0) | O_NONBLOCK); }
inline int pollFds(PollFd* f, size_t n, int ms) { return ::poll(f, n, ms); }
inline void socketTimeouts(int fd, int sec) { timeval tv{sec, 0}; setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv); setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv); }
inline void reuseAddress(int fd) { int one = 1; setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one); }
inline int socketError(int fd) { int e = 0; socklen_t n = sizeof e; getsockopt(fd, SOL_SOCKET, SO_ERROR, &e, &n); return e; }
inline void* openLibrary(std::initializer_list<const char*> names) {
    string dir = selfPath(); dir = dir.substr(0, dir.find_last_of('/') + 1);
    for (auto n : names) { if (n[0] != '/' && !dir.empty()) if (void* h = dlopen((dir + n).c_str(), RTLD_NOW)) return h;  // المرفقة مع المحرك أولاً
        if (void* h = dlopen(n, RTLD_NOW)) return h; }
    return nullptr;
}
inline void* symbol(void* h, const char* n) { return dlsym(h, n); }
inline void localTime(std::time_t t, std::tm& out) { localtime_r(&t, &out); }
#endif
}}
