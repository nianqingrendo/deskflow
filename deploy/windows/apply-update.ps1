# 仅在 Windows 便携版退出后安装已验证的升级包，保留原配置与上一版。
# SPDX-FileCopyrightText: 2026 Deskflow contributors
# SPDX-License-Identifier: MIT
$ErrorActionPreference = 'Stop'
$timeoutMs = 60000
$maxBytes = 512MB
$programs = @('deskflow.exe', 'deskflow-core.exe')
$target = [IO.Path]::GetFullPath($env:DESKFLOW_TARGET)
$archive = [IO.Path]::GetFullPath($env:DESKFLOW_ARCHIVE)
$parent = [IO.Path]::GetDirectoryName($target)
$stage = Join-Path $parent ('Deskflow-staging-' + [guid]::NewGuid().ToString('N'))
$backup = Join-Path $parent ('Deskflow-previous-' + [guid]::NewGuid().ToString('N'))
$settings = Join-Path $target 'settings'
$log = Join-Path ([IO.Path]::GetDirectoryName($archive)) 'update.log'
try {
    if (-not [IO.File]::Exists((Join-Path $settings 'Deskflow.conf')) -or
        (Get-Item -LiteralPath $target).Attributes.HasFlag([IO.FileAttributes]::ReparsePoint)) {
        throw '要求独立的便携版安装目录'
    }
    $supported = '^(docs|plugins|settings|translations|deskflow(-core)?\.exe|[^\\]+\.dll|LICENSE(_EXCEPTION)?|README\.txt)$'
    if (Get-ChildItem -LiteralPath $target -Force | Where-Object { $_.Name -notmatch $supported -or
            $_.Attributes.HasFlag([IO.FileAttributes]::ReparsePoint) }) {
        throw '安装目录包含其他文件或链接，已取消自动替换'
    }
    $owner = Get-Process -Id ([int]$env:DESKFLOW_PARENT) -ErrorAction SilentlyContinue
    if ($owner -and -not $owner.WaitForExit($timeoutMs)) { throw '原程序仍在运行' }
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    $inputFile = [IO.File]::OpenRead($archive)
    try {
        if ($inputFile.Length -gt $maxBytes) { throw '升级包文件过大' }
        $hasher = [Security.Cryptography.SHA256]::Create()
        try {
            $actual = [BitConverter]::ToString($hasher.ComputeHash($inputFile)).Replace('-', '')
        } finally { $hasher.Dispose() }
        if ($actual -ne $env:DESKFLOW_DIGEST) {
            throw '升级包大小或摘要不匹配'
        }
        $zip = [IO.Compression.ZipFile]::OpenRead($archive)
        try {
            [long]$total = 0
            foreach ($entry in $zip.Entries) {
                $name = $entry.FullName.Replace('/', '\')
                $total += $entry.Length
                if ($total -gt $maxBytes -or $name -match '(^\\|:|(^|\\)\.\.?(\\|$)|^settings(\\|$))' -or
                    -not [IO.Path]::GetFullPath((Join-Path $stage $name)).StartsWith($stage + '\', [StringComparison]::OrdinalIgnoreCase)) {
                    throw '升级包内容或路径无效'
                }
            }
        } finally { $zip.Dispose() }
        [IO.Compression.ZipFile]::ExtractToDirectory($archive, $stage)
    } finally { $inputFile.Dispose() }

    foreach ($exe in $programs) {
        $old = (Get-Item -LiteralPath (Join-Path $target $exe)).VersionInfo
        $new = (Get-Item -LiteralPath (Join-Path $stage $exe)).VersionInfo
        if ([version]$new.ProductVersion -ne [version]$env:DESKFLOW_VERSION -or
            [version]$new.ProductVersion -le [version]$old.ProductVersion) { throw '拒绝降级或版本不匹配的安装包' }
    }
    if (-not [IO.File]::Exists((Join-Path $stage 'plugins\platforms\qwindows.dll'))) { throw '缺少窗口组件' }
    if (Get-ChildItem -LiteralPath $settings -Force -Recurse -Attributes ReparsePoint) { throw '配置目录中包含链接' }
    Copy-Item -LiteralPath $settings -Destination (Join-Path $stage 'settings') -Recurse -Force
    [IO.Directory]::Move($target, $backup)
    try {
        [IO.Directory]::Move($stage, $target)
    } catch [IO.IOException], [UnauthorizedAccessException], [System.Management.Automation.MethodInvocationException] {
        if (-not [IO.Directory]::Exists($target)) { [IO.Directory]::Move($backup, $target) }
        throw
    }
    [IO.File]::WriteAllText($log, ('已完成升级，前一版保存在 ' + $backup))
    if ([IO.Path]::GetFileName($archive) -eq 'Deskflow-win-x64-update.zip' -and
        [IO.Path]::GetFileName([IO.Path]::GetDirectoryName($archive)) -match '^update-[a-zA-Z0-9]{6}$') {
        [IO.File]::Delete($archive)
    }
} finally {
    if (-not [IO.File]::Exists($log)) { [IO.File]::WriteAllText($log, ('升级未完成。' + $Error[0])) }
}
