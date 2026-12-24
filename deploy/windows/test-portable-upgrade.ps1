# SPDX-FileCopyrightText: 2026 Deskflow contributors
# SPDX-License-Identifier: MIT
param([Parameter(Mandatory)][string]$PackageRoot)
$ErrorActionPreference = 'Stop'

function Invoke-PortableUpgrade($target, $archive, $version) {
    $start = [Diagnostics.ProcessStartInfo]::new("$env:SystemRoot\System32\WindowsPowerShell\v1.0\powershell.exe")
    $start.UseShellExecute = $false
    $start.Environment['DESKFLOW_PARENT'] = '2147483647' # 上一版已经退出
    $start.Environment['DESKFLOW_TARGET'] = $target
    $start.Environment['DESKFLOW_ARCHIVE'] = $archive
    $start.Environment['DESKFLOW_DIGEST'] = (Get-FileHash -LiteralPath $archive).Hash
    $start.Environment['DESKFLOW_VERSION'] = $version
    $script = [IO.File]::ReadAllText("$PSScriptRoot\apply-update.ps1")
    foreach ($arg in @('-NoProfile', '-NonInteractive', '-Command', $script)) { $start.ArgumentList.Add($arg) }
    $updater = [Diagnostics.Process]::Start($start)
    try {
        if (-not $updater.WaitForExit(60000)) { throw '升级进程超时' }
        $log = [IO.File]::ReadAllText((Join-Path (Split-Path $archive) 'update.log'))
        if ($updater.ExitCode -ne 0 -or (Test-Path -LiteralPath $archive)) { throw "升级失败或未清理更新包，$log" }
        return $log
    } finally {
        if (-not $updater.HasExited) { $updater.Kill($true); $updater.WaitForExit() }
        $updater.Dispose()
    }
}

function Test-UpgradedWindow($target) {
    $start = [Diagnostics.ProcessStartInfo]::new("$target\deskflow.exe")
    $start.UseShellExecute = $false
    $start.WorkingDirectory = $target
    $start.Environment['QT_QPA_PLATFORM'] = 'windows'
    $app = [Diagnostics.Process]::Start($start)
    try {
        $timer = [Diagnostics.Stopwatch]::StartNew()
        do {
            Start-Sleep -Milliseconds 100
            $app.Refresh()
            if ($app.HasExited) { throw "新版启动时退出，退出码 $($app.ExitCode)" }
            if ($timer.Elapsed.TotalSeconds -gt 20) { throw "未找到新版主窗口，当前标题 $($app.MainWindowTitle)" }
        } until ($app.MainWindowHandle -ne 0 -and $app.MainWindowTitle -like 'Deskflow*')
        Write-Host "已打开 $($app.MainWindowTitle)，耗时 $($timer.ElapsedMilliseconds) ms"
        if (-not $app.CloseMainWindow() -or -not $app.WaitForExit(10000) -or $app.ExitCode -ne 0) {
            throw '新版未能正常关闭'
        }
    } finally {
        if (-not $app.HasExited) { $app.Kill($true); $app.WaitForExit() }
        $app.Dispose()
    }
}

$work = [IO.Directory]::CreateTempSubdirectory('Deskflow-upgrade-').FullName
try {
    $previous = '1.27.0.16'
    $url = "https://github.com/nianqingrendo/deskflow/releases/download/df-$previous/Deskflow-win-x64-portable.zip"
    $zip = "$work\previous.zip"
    Invoke-WebRequest -Uri $url -OutFile $zip -TimeoutSec 60 -MaximumRetryCount 2
    if ((Get-FileHash $zip).Hash -ne '55bdb882711f2afab9faa627dcc6172d8940ececb269eb22024364f8922c9ec9') {
        throw "上一版 $previous 下载摘要不匹配"
    }
    [IO.Compression.ZipFile]::ExtractToDirectory($zip, "$work\old")
    $cores = @(Get-ChildItem "$work\old" -Recurse -File -Filter deskflow-core.exe)
    if ($cores.Count -ne 1) { throw '旧包内缺少唯一核心程序' }
    $target = $cores[0].DirectoryName
    $config = 'settings\Deskflow.conf'
    [IO.File]::WriteAllLines("$target\$config", [string[]]@(
        '[core]', 'computerName=Deskflow-CI', '[security]', 'tlsEnabled=false',
        '[gui]', 'autoHide=false', 'enableUpdateCheck=false', 'startCoreWithGui=false', 'closeToTray=false',
        'logExpanded=true'
    ))
    $settingsHash = (Get-FileHash "$target\$config").Hash
    $version = (Get-Item -LiteralPath "$PackageRoot\deskflow.exe").VersionInfo.ProductVersion
    $archiveName = 'Deskflow-win-x64-update.zip'
    $stage = (New-Item -ItemType Directory -Path "$work\update-test01").FullName
    $payload = [IO.Directory]::CreateDirectory("$work\payload").FullName
    Get-ChildItem -LiteralPath $PackageRoot -Force |
        Where-Object { $_.Name -ne 'settings' } | Copy-Item -Destination $payload -Recurse
    [IO.Compression.ZipFile]::CreateFromDirectory($payload, "$stage\$archiveName")
    $log = Invoke-PortableUpgrade $target "$stage\$archiveName" $version
    $backups = @(Get-ChildItem (Split-Path $target) -Directory -Filter 'Deskflow-previous-*')
    if ($backups.Count -ne 1 -or $log -ne "已完成升级，前一版保存在 $($backups[0].FullName)") {
        throw "备份与更新日志不一致，$log"
    }
    $backup = $backups[0].FullName
    foreach ($exe in @('deskflow.exe', 'deskflow-core.exe')) {
        if ((Get-Item "$backup\$exe").VersionInfo.ProductVersion -ne $previous -or
            (Get-Item "$target\$exe").VersionInfo.ProductVersion -ne $version -or
            (Get-FileHash "$target\$exe").Hash -ne (Get-FileHash -LiteralPath "$PackageRoot\$exe").Hash) {
            throw "升级后 $exe 版本或摘要不符"
        }
    }
    foreach ($dir in @($target, $backup)) {
        if ((Get-FileHash "$dir\$config").Hash -ne $settingsHash) { throw "配置未保留在 $dir" }
    }
    Test-UpgradedWindow $target
    Write-Host "$previous -> $version 已验证程序、配置、备份、日志、启动和退出"
} finally {
    Remove-Item -LiteralPath $work -Recurse -Force
}
