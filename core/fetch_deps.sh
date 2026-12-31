#!/bin/sh
# يجلب اعتماديات الإصدار إلى المجلد المعطى: SQLite (المصدر الرسمي المضمن في better-sqlite3) و OpenSSL لـ Windows (conda-forge)
set -e
D=${1:?الاستعمال: fetch_deps.sh <مجلد>}; mkdir -p "$D/openssl-win" "$D/tmp"; cd "$D/tmp"
npm pack better-sqlite3@11.10.0 >/dev/null && tar xzf better-sqlite3-11.10.0.tgz && cp package/deps/sqlite3/sqlite3.c ..
curl -fsSL -o ssl.conda https://conda.anaconda.org/conda-forge/win-64/openssl-3.5.9-hf411b9b_0.conda
python3 - <<'P'
import zipfile, tarfile, zstandard, glob
zipfile.ZipFile('ssl.conda').extractall('ssl')
for f in glob.glob('ssl/*.tar.zst'):
    with open(f,'rb') as h, zstandard.ZstdDecompressor().stream_reader(h) as r, tarfile.open(fileobj=r, mode='r|') as t: t.extractall('ssl', filter='data')
P
cp ssl/Library/bin/libssl-3-x64.dll ssl/Library/bin/libcrypto-3-x64.dll ../openssl-win/
cd .. && rm -rf tmp
sha256sum sqlite3.c openssl-win/*.dll
