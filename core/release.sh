#!/bin/sh
# بناء محركات كل المنصات وحزمة VSIX.
# المتطلبات: pip install ziglang ، حزمة g++-mingw-w64-x86-64 ، Node.js
#   DEPS=<مجلد> يحوي: sqlite3.c (amalgamation) و openssl-win/ (libssl-3-x64.dll libcrypto-3-x64.dll LICENSE.txt)
# الاستعمال: core/release.sh [linux-x64|linux-arm64|darwin-x64|darwin-arm64|win32-x64|vsix|all]
set -e
ROOT=$(cd "$(dirname "$0")/.." && pwd); OUT="$ROOT/vscode-extension/bin"; DEPS=${DEPS:?حدد DEPS}
SRC="$ROOT/core/src/main.cpp"; SQL="-DSQLITE_THREADSAFE=1 -DSQLITE_OMIT_LOAD_EXTENSION"
ZIG="python3 -m ziglang"
build() {
  d="$OUT/$1"; rm -rf "$d"; mkdir -p "$d"; cp -r "$ROOT/core/lib" "$d/lib"
  case $1 in
    linux-x64) t=x86_64-linux-gnu.2.28; so=libsqlite3.so.0; ex="-ldl -pthread";;
    linux-arm64) t=aarch64-linux-gnu.2.28; so=libsqlite3.so.0; ex="-ldl -pthread";;
    darwin-x64) t=x86_64-macos; so=libsqlite3.dylib; ex="";;
    darwin-arm64) t=aarch64-macos; so=libsqlite3.dylib; ex="";;
    win32-x64)
      x86_64-w64-mingw32-g++-posix -std=c++17 -O3 -s -static "$SRC" -o "$d/arab.exe" -lws2_32 -lcrypt32 -lshell32 -Wa,-mbig-obj
      x86_64-w64-mingw32-gcc-posix -O2 -s -shared -static $SQL "$DEPS/sqlite3.c" -o "$d/sqlite3.dll"
      cp "$DEPS/openssl-win/"*.dll "$d/"; echo "بُني $1"; return;;
    *) echo "هدف غير معروف: $1"; exit 2;;
  esac
  $ZIG c++ -target $t -std=c++17 -O3 -s "$SRC" -o "$d/arab" $ex
  $ZIG cc -target $t -O2 -s -shared $SQL "$DEPS/sqlite3.c" -o "$d/$so"
  rm -f "$d/"*.pdb; echo "بُني $1"
}
vsix() { python3 "$ROOT/tools/package_vsix.py"; }  # أسماء ASCII وتحقق من الحزمة
case ${1:-all} in
  all) for p in linux-x64 linux-arm64 darwin-x64 darwin-arm64 win32-x64; do build $p; done; vsix;;
  vsix) vsix;;
  *) build $1;;
esac
