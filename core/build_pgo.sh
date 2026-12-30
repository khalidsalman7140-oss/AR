#!/bin/sh
# بناء محسَّن بالتوجيه من تشغيل فعلي (GCC)
set -e
cd "$(dirname "$0")"
rm -rf .pgo; mkdir .pgo
FLAGS="-std=c++17 -O3 ${EXTRA_FLAGS:-}"
${CXX:-g++} $FLAGS -fprofile-generate=.pgo -c src/main.cpp -o .pgo/main.o
${CXX:-g++} $FLAGS -fprofile-generate=.pgo .pgo/main.o -o arab -ldl -pthread
for f in tests/cases/*.arab bench/*.arab; do ./arab شغل "$f" >/dev/null 2>&1 || true; done
${CXX:-g++} $FLAGS -fprofile-use=.pgo -fprofile-partial-training -c src/main.cpp -o .pgo/main.o
${CXX:-g++} $FLAGS -fprofile-use=.pgo .pgo/main.o -o arab -ldl -pthread
rm -rf .pgo
echo "بُني ./arab (PGO)"
