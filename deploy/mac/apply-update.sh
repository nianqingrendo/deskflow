#!/bin/bash
# 退出后校验并原子交换 Deskflow.app。参数为 ZIP 路径、SHA-256、应用路径、父进程 PID、发布签名和目标版本。
# 成功保留上版应用并返回 0，失败返回非零，绝不自动启动应用或更改系统安全设置。
# SPDX-License-Identifier: MIT

# 向标准错误报告参数中的失败原因。图形界面启动时也显示中文对话框，始终以非零状态退出。
update_error() {
  local message="$1"
  printf 'Deskflow 更新未安装。%s\n' "$message" >&2
  if [[ "$0" == deskflow-update ]]; then
    /usr/bin/osascript -e 'on run argv' \
      -e 'display dialog (item 1 of argv) with title "Deskflow 更新未安装" buttons {"知道了"} default button 1 with icon caution giving up after 120' \
      -e 'end run' "$message" >/dev/null || printf '无法显示更新提示。\n' >&2
  fi
  exit 1
}

# 比较新版与旧版的三段或四段数字版本。仅当第一个参数较新时返回 0，格式错误也返回非零。
is_newer_version() {
  local pattern='^([0-9]{1,9}\.){2,3}[0-9]{1,9}$'
  [[ "$1" =~ $pattern && "$2" =~ $pattern ]] || return 1
  /usr/bin/awk -v nextVersion="$1" -v previousVersion="$2" 'BEGIN {
    split(nextVersion, a, /[.]/)
    split(previousVersion, b, /[.]/)
    for (i = 1; i <= 4; ++i) {
      if (a[i] + 0 != b[i] + 0) exit (a[i] + 0 > b[i] + 0 ? 0 : 1)
    }
    exit 1
  }'
}

# 从参数指定的应用读取已验证的版本号。结构、标识或签名无效时返回非零，不执行包内代码。
app_version() {
  local app="$1" plist="$1/Contents/Info.plist" bin="$1/Contents/MacOS"
  [[ -d "$app" && ! -L "$app" && -f "$plist" && ! -L "$plist" ]] || return 1
  [[ -x "$bin/Deskflow" && -x "$bin/deskflow-core" && ! -L "$bin/Deskflow" && ! -L "$bin/deskflow-core" ]] || return 1
  [[ "$(/usr/bin/plutil -extract CFBundleIdentifier raw -o - "$plist")" == org.deskflow.deskflow ]] || return 1
  [[ "$(/usr/bin/plutil -extract CFBundleExecutable raw -o - "$plist")" == Deskflow ]] || return 1
  /usr/bin/codesign --verify --all-architectures --strict --deep "$app" || return 1
  /usr/bin/codesign --verify --all-architectures --strict "$bin/deskflow-core" || return 1
  /usr/bin/plutil -extract CFBundleVersion raw -o - "$plist"
}

# 只接受 Deskflow.app 及 ditto 的资源分支。参数为 ZIP 路径，发现异常条目或读取失败时返回非零。
check_archive() {
  /usr/bin/unzip -Z1 "$1" | /usr/bin/awk '
    /(^|\/)\.\.?($|\/)|\\|[[:cntrl:]]/ { exit 1 }
    /^Deskflow\.app\/Contents\// { found = 1; next }
    /^Deskflow\.app\/$/ || /^__MACOSX\/$/ || /^__MACOSX\/\._Deskflow\.app$/ || /^__MACOSX\/Deskflow\.app\// { next }
    { exit 1 }
    END { if (!found) exit 1 }
  '
}

# 信任锚内嵌在当前程序中。签名覆盖下载的整个 ZIP，在解压任何成员之前验证。
release_public_key() {
  /bin/cat <<'PEM'
-----BEGIN PUBLIC KEY-----
MFkwEwYHKoZIzj0CAQYIKoZIzj0DAQcDQgAE4j1yUXpdHiF8eVucGP79pPkLrAWW
g65dgmElsGrtzAk0lvpd4sAaj/CNBRm2LfIyW3cFUE1G90+LqlFdnfHONg==
-----END PUBLIC KEY-----
PEM
}

verify_release() {
  local archive="$1" signature="$2" directory="${1%/*}"
  [[ "$signature" =~ ^[A-Za-z0-9+/]{12,96}={0,2}$ ]] || return 1
  release_public_key > "$directory/release.pem" || return 1
  printf '%s' "$signature" | /usr/bin/base64 -D > "$directory/release.sig" || return 1
  /usr/bin/openssl dgst -sha256 -verify "$directory/release.pem" \
    -signature "$directory/release.sig" "$archive" || return 1
  /bin/rm -f "$directory/release.pem" "$directory/release.sig"
}

is_local_build() {
  /usr/bin/codesign -dvv "$1" 2>&1 | /usr/bin/grep -Fx 'Signature=adhoc' >/dev/null
}

check_candidate() {
  local current="$1" candidate="$2" expected="$3" exe output
  # 仅两端都是自用临时签名时使用已验证的独立发布签名。开发者签名版仍须通过系统评估。
  if ! is_local_build "$current" || ! is_local_build "$candidate"; then
    /usr/sbin/spctl --assess --type execute --verbose "$candidate" ||
      update_error "macOS 未批准此更新，现有应用保持不变。"
  fi
  for exe in Deskflow deskflow-core; do
    output="$("$candidate/Contents/MacOS/$exe" --version)" ||
      update_error "新版 $exe 无法启动，现有应用保持不变。"
    [[ "$output" == *"$expected ("* ]] || update_error "新版 $exe 的版本与发布信息不一致。"
  done
}

# 检查参数指定的应用内所有链接，包括 Qt 框架的版本链接。链接失效或指向包外时返回非零。
check_links() {
  local root link resolved target parent
  local PATH=/usr/bin:/bin:/usr/sbin:/sbin
  root="$(cd -P "$1" && pwd -P)" || return 1
  /usr/bin/find "$root" -type l -print0 | while IFS= read -r -d '' link; do
    [[ -e "$link" ]] || exit 1
    # 用系统 readlink 和 Bash 的物理路径解析，兼容未提供 realpath 的系统。
    resolved="$link"
    while [[ -L "$resolved" ]]; do
      target="$(readlink "$resolved")" || exit 1
      [[ "$target" != /* ]] || exit 1
      target="${resolved%/*}/$target"
      if [[ -d "$target" ]]; then
        resolved="$(cd -P "$target" && pwd -P)" || exit 1
      else
        parent="$(cd -P "${target%/*}" && pwd -P)" || exit 1
        resolved="$parent/${target##*/}"
      fi
      [[ "$resolved" == "$root/"* ]] || exit 1
    done
  done
}

# 使用 macOS 的 renamex_np(RENAME_SWAP) 原子交换两个路径，失败时不做非原子回退。
# 两个参数都须为同一文件系统上的现有目录。交换成功返回 0，系统拒绝或接口不可用返回非零。
swap_apps() {
  /usr/bin/osascript -l JavaScript - "$1" "$2" <<'JXA'
ObjC.import("Foundation");
ObjC.bindFunction("renamex_np", ["int", ["char *", "char *", "unsigned int"]]);
function run(paths) {
  const RENAME_SWAP = 0x00000002;
  if ($.renamex_np(paths[0], paths[1], RENAME_SWAP) !== 0) {
    throw new Error("文件系统拒绝原子交换应用目录");
  }
}
JXA
}

# 处理启动参数。只清理新建的暂存副本，任何可能含有用户原版应用的目录都予以保留。
apply_update() {
  set -euo pipefail
  export PATH=/usr/bin:/bin:/usr/sbin:/sbin
  umask 077
  [[ $# == 6 ]] || update_error "启动参数不完整。"
  local zip="$1" digest="$2" target="$3" pid="$4" signature="$5" expected="$6"
  local parent stage candidate copied checksum old_version new_version ticket
  local -r wait_limit=60
  [[ "$zip" == /* && -f "$zip" && ! -L "$zip" && "$digest" =~ ^[0-9a-f]{64}$ ]] ||
    update_error "更新包路径或校验值无效。"
  [[ "$target" == /*/Deskflow.app && -d "$target" && ! -L "$target" ]] ||
    update_error "找不到已安装的 Deskflow.app。"
  [[ "$pid" =~ ^[1-9][0-9]{0,8}$ ]] || update_error "应用进程标识无效。"
  parent="$(cd -P "${target%/*}" && pwd -P)" || update_error "无法访问应用目录。"
  target="$parent/Deskflow.app"
  stage="$(/usr/bin/mktemp -d "$parent/.deskflow-update.XXXXXXXX")" ||
    update_error "无法写入应用所在目录，请从可写目录运行 Deskflow。"
  # Bash 在 EXIT 陷阱运行前可能已经离开本函数，因此将当前私有暂存路径保存到全局变量。
  update_scratch="$stage"
  trap '/bin/rm -rf "$update_scratch"' EXIT
  copied="$stage/update.zip"
  candidate="$stage/Deskflow.app"
  /usr/bin/ditto "$zip" "$copied" || update_error "无法暂存更新包。"
  checksum="$(/usr/bin/shasum -a 256 < "$copied")" || update_error "无法计算更新包摘要。"
  [[ "${checksum%% *}" == "$digest" ]] || update_error "更新包摘要不匹配，原版本保留。"
  verify_release "$copied" "$signature" || update_error "更新包发布签名无效，原版本保留。"
  for ((ticket = 0; ticket < wait_limit; ++ticket)); do
    kill -0 "$pid" 2>/dev/null || break
    /bin/sleep 1
  done
  ((ticket < wait_limit)) || update_error "Deskflow 尚未退出，原版本保留。"

  old_version="$(app_version "$target")" || update_error "已安装应用的标识或签名不正确。"
  check_archive "$copied" || update_error "更新包结构不符合要求。"
  /usr/bin/ditto -x -k "$copied" "$stage" || update_error "解压更新包失败。"
  /bin/rm -f "$copied" || update_error "无法清理更新包副本。"
  check_links "$candidate" || update_error "更新包包含无效的应用链接。"
  new_version="$(app_version "$candidate")" || update_error "新应用的标识或签名不正确。"
  is_newer_version "$new_version" "$old_version" || update_error "更新版本没有高于已安装版本。"
  [[ "$new_version" == "$expected" ]] || update_error "更新包版本与发布信息不一致。"
  check_candidate "$target" "$candidate" "$expected"
  [[ "$(app_version "$target")" == "$old_version" ]] || update_error "安装目录在更新期间已变化。"

  # 从此处开始，暂存目录可能保存旧版。即使进程被中断也不能删除它。
  trap - EXIT
  swap_apps "$target" "$candidate" || update_error "无法原子替换应用，请检查目录权限。"
  if [[ "$(app_version "$target")" != "$new_version" ]]; then
    swap_apps "$target" "$candidate" || update_error "自动恢复失败，原版备份位于 $candidate"
    update_error "新版校验失败，已恢复原版本。"
  fi
  if [[ "$zip" == */update-??????/Deskflow-mac-arm64-update.zip ]]; then
    /bin/rm -f "$zip" || printf '已安装更新，清理下载包失败。\n' >&2
  fi
  printf '更新完成，旧版保存在 %s。下次启动将使用新版。\n' "$candidate"
}

# 供脚本独立调用或由客户端通过 /bin/bash -c 传入。被测试脚本加载时仅定义函数。
if [[ "${BASH_SOURCE[0]:-$0}" == "$0" ]]; then
  apply_update "$@"
fi
