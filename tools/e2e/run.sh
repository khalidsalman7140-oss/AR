#!/bin/sh
# الاستعمال: run.sh <ملف.vsix> <مسار codium>   (يحتاج xvfb على Linux)
VSIX=$(realpath "$1"); CODE=$2; HERE=$(cd "$(dirname "$0")" && pwd)
T=$(mktemp -d); mkdir -p "$T/ws" "$T/ext" "$T/user/User"
printf '{"security.workspace.trust.enabled": false, "extensions.autoUpdate": false}' > "$T/user/User/settings.json"
ROOT_FLAGS="--no-sandbox --user-data-dir=$T/user --extensions-dir=$T/ext"
"$(dirname "$CODE")/bin/codium" $ROOT_FLAGS --install-extension "$VSIX" || exit 1
E2E_REPORT="$T/report.txt" timeout 285 xvfb-run -a "$CODE" $ROOT_FLAGS --disable-gpu --disable-workspace-trust --skip-welcome --skip-release-notes \
  --extensionDevelopmentPath="$HERE/harness" --extensionTestsPath="$HERE/suite.js" "$T/ws" > "$T/codium.log" 2>&1
code=$?; cat "$T/report.txt" 2>/dev/null || tail -n 30 "$T/codium.log"; echo "exit=$code  logs=$T"; exit $code
