# Deskflow 自维护分支

基于上游 v1.27.0，适用于 Windows x64 键鼠控制 Apple Silicon 或 Intel Mac。[Mac 通用版](https://github.com/nianqingrendo/deskflow/releases?q=df-mac-) · [Windows 便携版](https://github.com/nianqingrendo/deskflow/releases/latest) · [Windows 构建及测试](workflows/portable-windows.yml) · [macOS 构建及测试](workflows/portable-mac.yml)

## 首次安装

- Windows 请将带 `portable` 的 ZIP 解压到独立、可写的固定目录，保留 `settings/Deskflow.conf`，在该目录运行 `.\deskflow.exe`。已有配置先备份整个 `settings`，其中含本机证书，请勿上传。便携版不支持在登录屏幕或 UAC 提示中提供服务。
- macOS 14 及以上请使用通用 DMG（文件名保留 arm64 以兼容旧版更新器），将 Deskflow.app 拖入“应用程序”，运行 `open /Applications/Deskflow.app`。首次运行请按系统提示授予辅助功能权限。自用版采用本地代码签名，未获 Apple 公证。更新后若无法启动，请在“隐私与安全性 → 辅助功能”中移除旧条目，重新添加应用程序目录中的 Deskflow。[macOS 安全策略](https://support.apple.com/zh-cn/102445)可能阻止运行或自动替换，请保留可用的旧版。
- 成品包包含程序依赖，无需安装开发工具。选定服务端和客户端，设置屏幕位置和服务端地址，核对 TLS 指纹后连接。不要复制其他设备的私钥。

## 键位与文件

在 Windows 服务端添加名称含 Mac、MacBook、Mac-mini 或 iMac 等独立片段的新设备时，会预设 Ctrl → Command、Win → Control、Alt 和 Alt Gr → Option。名称不匹配时，在设备设置中选择“应用 Mac 键位”。手动保存的键位优先。

用文件菜单或托盘的“设置共享文件夹”指定路径，之后点“打开共享文件夹”，或在窗口内按 Ctrl+Shift+O。Windows 支持本地目录与 UNC，macOS 支持已挂载目录和不含凭据的 SMB 地址。目录位置仅保存在当前设备。共享依赖已有网络和系统权限。文件由资源管理器或 Finder 复制，不经键鼠连接传输。

剪贴板仍传输文本、HTML 与位图。切换屏幕时优先发送进入事件，再检查剪贴板。跳过超限数据，不调低用户设定的上限。基准测试分别测量网络缓冲和剪贴板大小计算，不能据此推算整机速度。

## 更新、验证与回退

在设置中启用自维护正式版检查后，启动时及每 24 小时检查一次。Mac 通过 GitHub 内容接口读取 [mac-updates 分支的 latest.json](https://github.com/nianqingrendo/deskflow/blob/mac-updates/latest.json)，只接受 `df-mac-` 版本。Windows 继续读取仓库的 Latest，仅接受 `df-` 加四段数字。两端都忽略预发布、同版本和旧版本。支持的平台自动下载对应更新 ZIP 并核对长度与 GitHub 提供的 SHA-256。摘要可验证下载完整性，无法替代独立的发行者签名。关闭选项可停止自动安装。

选择“退出”后安装，隐藏到托盘不会触发。下次手动启动时加载新版。Windows 便携版保留同级 `Deskflow-previous-*` 备份，日志在本机应用数据目录下的 `update-*/update.log`。macOS 在解压前用内置的 P-256 公钥验证整个 ZIP 的发布签名，随后检查应用标识、代码签名、目标版本和两个程序的启动情况。开发者签名版本还要求通过系统评估。成功后在同级隐藏目录 `.deskflow-update.*/Deskflow.app` 留存备份。回退前退出程序，保留现有目录并将备份移回原路径。

### 自用版 Mac 更新签名

旧版 1.27.0.6 的内置更新器要求系统批准新应用。首次升级到独立发布签名版本时请手动安装，之后可使用退出更新。启动仍受系统安全策略约束，辅助功能可能需要重新授权。若发布说明缺少签名，支持独立签名的 Mac 客户端只提示新版。

维护者应在发布前核对工作流提交、双架构测试和下载的 SHA-256。使用原发布 Mac 在仓库根目录运行以下命令，将输出的整行 HTML 注释单独放入对应 GitHub Release 正文，保留原始 ZIP。

```sh
swift deploy/mac/sign-update.swift sign /path/to/Deskflow-mac-arm64-update.zip
```

发布 Mac 版本时使用 `df-mac-` 加应用的四段版本号，使用 `gh release create --latest=false` 或在发布页面取消“Set as the latest release”。保留 `Deskflow-mac-arm64-update.zip` 这个固定文件名。发布后核对 Windows Latest 未变，再从公开的发布页面生成清单。例如，在 `mac-updates` 分支的独立工作目录执行以下命令，将 `tag` 换成本次版本。

```sh
tag=df-mac-1.27.0.12
gh api "repos/nianqingrendo/deskflow/releases/tags/$tag" --jq \
  '{tag_name,draft,prerelease,body,assets:[.assets[] | select(.name=="Deskflow-mac-arm64-update.zip") | {name,state,size,digest,browser_download_url}]}' > latest.json
```

清单应包含唯一的 Mac 更新包、正确摘要、正式版本和签名行。核对后仅向 `mac-updates` 分支提交该文件，随后按客户端的 GitHub 内容接口回读。不要将此清单合入代码分支。

私钥由该 Mac 的安全隔区保护。钥匙串保存加密引用，仓库只包含公钥。丢失密钥后无法为已有安装签发更新。更换发布设备时应先用旧密钥签发包含新公钥的过渡版，否则需要手动重新安装。首次为独立分支配置密钥时可运行 `swift deploy/mac/sign-update.swift init`，将打印的公钥写入安装脚本的 `release_public_key`。

## 从源码构建

完整依赖版本与命令见上方两个工作流。Windows 使用 Visual Studio 2022 C++ 开发环境、Ninja、CMake、Qt 6.11.3 和 OpenSSL 3，macOS 使用 Xcode 开发工具、CMake、Qt 6.11.3，通用构建从同一份经过校验的 OpenSSL 3 源码编译两种架构。Qt 未在搜索路径中时设置 `CMAKE_PREFIX_PATH`，OpenSSL 对应 `OPENSSL_ROOT_DIR`。使用含上游标签的完整 Git 历史，以生成第四段版本号。

```sh
git clone --branch codex/mac-signed-updates https://github.com/nianqingrendo/deskflow.git
cd deskflow
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTS=ON -DSKIP_BUILD_TESTS=ON -DBUILD_INSTALLER=ON
cmake --build build --parallel 4
ctest --test-dir build/src/unittests --output-on-failure --no-tests=error
```

以下保留上游项目说明和贡献者信息。

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="https://github.com/deskflow/deskflow-artwork/blob/main/logo/deskflow-logo-dark-200px.png?raw=true">
  <source media="(prefers-color-scheme: light)" srcset="https://github.com/deskflow/deskflow-artwork/blob/main/logo/deskflow-logo-light-200px.png?raw=true">
  <img alt="Deskflow" src="https://github.com/user-attachments/assets/f005b958-24df-4f4a-9bfd-4f834dae59d6">
</picture>

**Deskflow** is a free and open source keyboard and mouse sharing app.
Use the keyboard, mouse, or trackpad of one computer to control nearby computers,
and work seamlessly between them.
It's like a software KVM (but without the video).
TLS encryption is enabled by default. Wayland is supported. Clipboard sharing is supported.

> [!TIP]
>
> **Chat with us**
>
> - Main discussion on Matrix: [`#deskflow:matrix.org`](https://matrix.to/#/#deskflow:matrix.org) ([Matrix clients](https://matrix.org/ecosystem/clients/))
> - Discussion also happens on IRC: `#deskflow` or `#deskflow-dev` on [Libera Chat](https://libera.chat/)
> - Start a [new discussion](https://github.com/deskflow/deskflow/discussions) on our GitHub project.

## Download

[![Downloads: Stable Release](https://img.shields.io/github/downloads/deskflow/deskflow/latest/total?style=for-the-badge&logo=github&label=Download%20Stable)](https://github.com/deskflow/deskflow/releases/latest)&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;[![Downloads: Continuous Build](https://img.shields.io/github/downloads/deskflow/deskflow/continuous/total?style=for-the-badge&logo=github&label=Download%20Continuous)](https://github.com/deskflow/deskflow/releases/continuous)&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;[![Download From Flathub](https://img.shields.io/flathub/downloads/org.deskflow.deskflow?style=for-the-badge&logo=flathub&label=Download%20from%20flathub)](https://flathub.org/apps/org.deskflow.deskflow)

> [!NOTE]
> On Windows, you will need to install the
> [Microsoft Visual C++ Redistributable](https://learn.microsoft.com/en-us/cpp/windows/latest-supported-vc-redist?view=msvc-170#latest-microsoft-visual-c-redistributable-version).  
> Download latest: [`vc_redist.x64.exe`](https://aka.ms/vc14/vc_redist.x64.exe) [`vc_redist.arm64.exe`](https://aka.ms/vc14/vc_redist.arm64.exe)

> [!TIP]
> For macOS users, the easiest way to install and stay up to date is to use [Homebrew](https://brew.sh) with our [homebrew-tap](https://github.com/deskflow/homebrew-tap).
> macOS reports unsigned apps as damaged. This occurs because we do not use an Apple certificate for notarization. Review the source and follow [Apple’s guidance](https://support.apple.com/102445).

To use Deskflow, download one of our [packages](https://github.com/deskflow/deskflow/releases), install `deskflow` (from your package repository), or [build it](https://github.com/deskflow/deskflow/wiki/Building) from source.

## Stats

[![GitHub commit activity](https://img.shields.io/github/commit-activity/m/deskflow/deskflow?logo=github)](https://github.com/deskflow/deskflow/commits/master/)
[![GitHub top language](https://img.shields.io/github/languages/top/deskflow/deskflow?logo=github)](https://github.com/deskflow/deskflow/commits/master/)
[![GitHub License](https://img.shields.io/github/license/deskflow/deskflow?logo=github)](LICENSE)
[![REUSE status](https://api.reuse.software/badge/github.com/deskflow/deskflow)](https://api.reuse.software/info/github.com/deskflow/deskflow)

[![Quality Gate Status](https://sonarcloud.io/api/project_badges/measure?project=deskflow_deskflow&metric=alert_status)](https://sonarcloud.io/summary/new_code?id=deskflow_deskflow)
[![Coverage](https://sonarcloud.io/api/project_badges/measure?project=deskflow_deskflow&metric=coverage)](https://sonarcloud.io/summary/new_code?id=deskflow_deskflow)
[![Code Smells](https://sonarcloud.io/api/project_badges/measure?project=deskflow_deskflow&metric=code_smells)](https://sonarcloud.io/summary/new_code?id=deskflow_deskflow)
[![Vulnerabilities](https://sonarcloud.io/api/project_badges/measure?project=deskflow_deskflow&metric=vulnerabilities)](https://sonarcloud.io/summary/new_code?id=deskflow_deskflow)

[![CI](https://github.com/deskflow/deskflow/actions/workflows/continuous-integration.yml/badge.svg)](https://github.com/deskflow/deskflow/actions/workflows/continuous-integration.yml)
[![CodeQL Analysis](https://github.com/deskflow/deskflow/actions/workflows/codeql-analysis.yml/badge.svg)](https://github.com/deskflow/deskflow/actions/workflows/codeql-analysis.yml)
[![SonarCloud Analysis](https://github.com/deskflow/deskflow/actions/workflows/sonarcloud-analysis.yml/badge.svg)](https://github.com/deskflow/deskflow/actions/workflows/sonarcloud-analysis.yml)

## Contribute

[![Good first issues](https://img.shields.io/github/issues/deskflow/deskflow/good%20first%20issue?label=good%20first%20issues&color=%2344cc11)](https://github.com/deskflow/deskflow/labels/good%20first%20issue)

There are many ways to contribute to the Deskflow project.

We're a friendly, active, and welcoming community focused on building a great app.

Read our [Contributing](https://github.com/deskflow/deskflow/wiki/Contributing) page to get started.

For instructions on building Deskflow, use the wiki page: [Building](https://github.com/deskflow/deskflow/wiki/Building)

## Operating Systems

We support all major operating systems, including Windows, macOS, Linux, and Unix-like BSD-derived.

Windows 10 v1809 or higher is required.

macOS 13 or higher is required to use our CI builds for Apple Silicon machines. macOS 12 or higher is required for Intel macs or local builds.

Linux requires libei 1.3+ and libportal 0.8+ for the server/client. Additionally, Qt 6.7+ is required for the GUI.
Linux users with systems not meeting these requirements should use flatpak in place of a native package.

We officially support FreeBSD, and would also like to support: OpenBSD, NetBSD, DragonFly, Solaris.

## Repology

Repology monitors a huge number of package repositories and other sources comparing package
versions across them and gathering other information.

[![Repology](https://repology.org/badge/vertical-allrepos/deskflow.svg?columns=2&exclude_unsupported)](https://repology.org/project/deskflow/versions)

## Installing on macOS

When you install Deskflow on macOS, you need to allow accessibility access (Privacy & Security) to both the `Deskflow` app and the `deskflow` process.

If using Sequoia, you may also need to allow `Deskflow` under Local Network‍ settings (Privacy & Security).
When prompted by the OS, go to the settings and enable the access.

If you are upgrading and you already have `Deskflow` or `deskflow`
on the allowed list you will need to manually remove them before accessibility access can be granted to the new version.

For this fork, follow [Apple’s guidance on opening downloaded apps](https://support.apple.com/102445) and the installation instructions above.

It is recommended to install Deskflow using [Homebrew](https://brew.sh) from our [homebrew-tap](https://github.com/deskflow/homebrew-tap)

To add our tap, run:

```
brew tap deskflow/tap
```

Then install either:

- Stable: `brew install deskflow`
- Continuous: `brew install deskflow-dev`

## Similar Projects

In the open source developer community, similar projects collaborate for the improvement of all
mouse and keyboard sharing tools. We aim for idea sharing and interoperability.

- [**Lan Mouse**](https://github.com/feschber/lan-mouse) -
  Rust implementation with the goal of having native front-ends and interoperability with
  Deskflow/Synergy.
- [**Synergy**](https://symless.com/synergy) -
  Downstream commercial fork. Synergy sponsors Deskflow with financial support and contributes code ([learn more](https://github.com/deskflow/deskflow/wiki/Relationship-with-Synergy)).
- [**Input Leap**](https://github.com/input-leap/input-leap) -
  Inactive Deskflow/Synergy-derivative with the goal continuing Barrier development (now a dead fork).

## FAQ

### Is Deskflow compatible with Synergy, Input Leap, or Barrier?

Yes, Deskflow has network compatibility with all forks:

- Requires Deskflow >= v1.17.0.96
- Deskflow will _just work_ with Input Leap and Barrier (server or client).
- Connecting a Deskflow client to a Synergy 1 server will also _just work_.
- To connect a Synergy 1 client, you need to select the Synergy protocol in the Deskflow server settings.

_Note:_ Only Synergy 1 is compatible with Deskflow (Synergy 3 is not yet compatible).

### Is Deskflow compatible with Lan Mouse?

We would love to see compatibility with Lan Mouse. This may be quite an effort as currently the way they handle the generated input is very different.

### If I want to solve issues in Deskflow do I need to contribute to a fork?

We welcome PRs (pull requests) from the community. If you'd like to make a change, please feel
free to [start a discussion](https://github.com/deskflow/deskflow/discussions) or
[open a PR](https://github.com/deskflow/deskflow/wiki/Contributing).

### Is clipboard sharing supported?

Absolutely. The clipboard-sharing feature is a cornerstone feature of the product and we are
committed to maintaining and improving that feature.

### Is Wayland for Linux supported?

Yes! Wayland (the Linux display server protocol aimed to become the successor of the X Window
System) is an important platform for us.
The [`libei`](https://gitlab.freedesktop.org/libinput/libei) and
[`libportal`](https://github.com/flatpak/libportal) libraries enable
Wayland support for Deskflow. We would like to give special thanks to Peter Hutterer,
who is the author of `libei`, a major contributor to `libportal`, and the author of the Wayland
implementation in Deskflow. Others such as Olivier Fourdan and Povilas Kanapickas helped with the
Wayland implementation.

Some features _may_ be unavailable or broken on Wayland. Please see the [known Wayland issues](https://github.com/deskflow/deskflow/discussions/7499).

### Where did it all start?

Deskflow was first created as Synergy in 2001 by Chris Schoeneman.
Read about the [history of the project](https://github.com/deskflow/deskflow/wiki/History) on our
wiki.

## Meow'Dib (our mascot)

![Meow'Dib](https://github.com/user-attachments/assets/726f695c-3dfb-4abd-875d-ed658f6c610f)

## Deskflow Contributors

[![Sponsored by Synergy](https://raw.githubusercontent.com/deskflow/deskflow-artwork/b2c72a3e60a42dee793bd47efc275b5ee0bdaa5f/misc/synergy-sponsor.svg)](https://symless.com/synergy)

[Synergy](https://symless.com/synergy) sponsors the Deskflow project by contributing code and providing financial support ([learn more](https://github.com/deskflow/deskflow/wiki/Relationship-with-Synergy)).

Deskflow is made by possible by these contributors.

 <a href = "https://github.com/deskflow/deskflow/graphs/contributors">
   <img src = "https://contrib.rocks/image?repo=deskflow/deskflow"/>
 </a>

## License

This project is licensed under [GPL-2.0](LICENSE) with an [OpenSSL exception](../LICENSES/LicenseRef-OpenSSL-Exception.txt).
