#!/bin/bash
# SPDX-License-Identifier: MIT
set -euo pipefail
app="${1:?missing application path}"
version="${2:?missing expected version}"
contents="$app/Contents"
[[ "$(plutil -extract CFBundleVersion raw -o - "$contents/Info.plist")" == "$version" ]]
codesign --verify --strict --deep --all-architectures "$app"

check_binary() {
  local arches dependencies
  arches=" $(lipo -archs "$1") "
  [[ "$arches" == *" arm64 "* && "$arches" == *" x86_64 "* ]] || {
    echo "Missing architecture in $1 ($arches)" >&2
    return 1
  }
  dependencies="$(otool -arch all -L "$1")"
  if grep -Eq '^[[:space:]]+/(Users|opt|usr/local|private|Volumes)/' <<< "$dependencies"; then
    echo "$1 links to a build machine dependency" >&2
    return 1
  fi
}

for framework in "$contents"/Frameworks/*.framework; do
  check_binary "$framework/$(basename "$framework" .framework)"
done
find "$contents" -type f -name '*.dylib' -print0 | while IFS= read -r -d '' binary; do
  check_binary "$binary"
done

for name in Deskflow deskflow-core; do
  exe="$contents/MacOS/$name"
  check_binary "$exe"
  codesign --verify --strict --all-architectures "$exe"
  # A valid signature alone does not prove that dyld can load Qt on the current CPU.
  output="$(env -i HOME="$HOME" PATH=/usr/bin:/bin /usr/bin/arch "-$(uname -m)" "$exe" --version)"
  printf '%s\n' "$output"
  [[ "$output" == *"$version ("* ]]
done
