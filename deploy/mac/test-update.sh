#!/bin/bash
# SPDX-License-Identifier: MIT
# Test the embedded installer with a disposable signing key. Never ship the test key.
set -euo pipefail
umask 077
source deploy/mac/apply-update.sh
work="$(mktemp -d "${TMPDIR:-/tmp}/deskflow-test.XXXXXXXX")"
trap 'rm -rf "$work"' EXIT
target="$work/测试 目录/Deskflow.app"
archive="${1:?missing update ZIP}"
digest="$(shasum -a 256 < "$archive" | awk '{print $1}')"
ditto -x -k "$archive" "${target%/*}"
version="$(app_version "$target")"
is_newer_version 1.27.0.10 1.27.0.9
if is_newer_version 1.27.0 1.27.0.0 || is_newer_version invalid "$version"; then
  echo "Invalid version accepted" >&2
  exit 1
fi

export TEST_KEY_PASSWORD="$(openssl rand -hex 32)"
openssl genpkey -algorithm EC -pkeyopt ec_paramgen_curve:prime256v1 -aes-256-cbc \
  -pass env:TEST_KEY_PASSWORD -out "$work/test.key"
openssl pkey -in "$work/test.key" -passin env:TEST_KEY_PASSWORD -pubout -out "$work/test.pem"
signature="$(openssl dgst -sha256 -sign "$work/test.key" -passin env:TEST_KEY_PASSWORD "$archive" | /usr/bin/base64)"
unset TEST_KEY_PASSWORD
rm "$work/test.key"
/usr/bin/true &
ended=$!
wait "$ended"

expect_refusal() {
  local before
  before="$(app_version "$target")"
  if (apply_update "$archive" "$1" "$target" "$ended" "$2" "$3") 2>"$work/error"; then
    echo "Unexpected installation" >&2
    exit 1
  fi
  grep -F "$4" "$work/error"
  [[ "$(app_version "$target")" == "$before" ]]
}

expect_refusal "$(printf '%064d' 0)" "$signature" "$version" "更新包摘要不匹配"
expect_refusal "$digest" "$signature" "$version" "更新包发布签名无效"
release_public_key() { /bin/cat "$work/test.pem"; }
expect_refusal "$digest" "" "$version" "更新包发布签名无效"
expect_refusal "$digest" "$signature" "$version" "更新版本没有高于已安装版本"

old=1.26.0.0
plutil -replace CFBundleVersion -string "$old" "$target/Contents/Info.plist"
/usr/bin/python3 deploy/mac/sign-app.py "$target"
[[ "$(app_version "$target")" == "$old" ]]
expect_refusal "$digest" "$signature" "1.27.0.999" "更新包版本与发布信息不一致"
(apply_update "$archive" "$digest" "$target" "$ended" "$signature" "$version")
[[ "$(app_version "$target")" == "$version" ]]
backups=("$work/测试 目录"/.deskflow-update.*/Deskflow.app)
[[ "${#backups[@]}" == 1 && "$(app_version "${backups[0]}")" == "$old" ]]
