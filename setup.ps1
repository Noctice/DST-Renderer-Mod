# Windows PowerShell 5.1. Only install into the requested game's bin64.
[CmdletBinding()]
param(
    [ValidateSet('Install', 'Uninstall', 'Status')]
    [string]$Action = 'Status',
    [string]$GameRoot,
    [switch]$AutoDetect
)
$ErrorActionPreference = 'Stop'

function Test-DstRoot([string]$Path) {
    if (!$Path) { return $false }
    return [IO.File]::Exists([IO.Path]::Combine($Path, 'bin64', 'dontstarve_steam_x64.exe'))
}

function Find-DstRoot {
    # Prefer the nearby copy when the package is extracted inside a game tree.
    $dir = [IO.DirectoryInfo]$PSScriptRoot
    for ($i = 0; $i -le 2 -and $dir; $i++) {
        if (Test-DstRoot $dir.FullName) { return $dir.FullName }
        $dir = $dir.Parent
    }

    $app = 'HKLM:\SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\Steam App 322330'
    $installed = (Get-ItemProperty -LiteralPath $app -ErrorAction SilentlyContinue).InstallLocation
    if (Test-DstRoot $installed) { return $installed }

    $steam = (Get-ItemProperty -LiteralPath 'HKCU:\Software\Valve\Steam' -ErrorAction SilentlyContinue).SteamPath
    if (!$steam) {
        $steam = (Get-ItemProperty -LiteralPath 'HKLM:\SOFTWARE\WOW6432Node\Valve\Steam' -ErrorAction SilentlyContinue).InstallPath
    }
    if (!$steam) { return }
    $libraries = @($steam)
    $vdf = Join-Path $steam 'steamapps\libraryfolders.vdf'
    foreach ($line in (Get-Content -LiteralPath $vdf -Encoding UTF8 -ErrorAction SilentlyContinue)) {
        if ($line -match '^\s*"path"\s+"([^"]+)"') {
            $libraries += $Matches[1].Replace('\\','\')
        }
    }
    foreach ($library in $libraries) {
        $candidate = Join-Path $library "steamapps\common\Don't Starve Together"
        if (Test-DstRoot $candidate) { return $candidate }
    }
}

if (!$PSBoundParameters.ContainsKey('GameRoot')) {
    if ($AutoDetect) {
        $GameRoot = Find-DstRoot
        if (!$GameRoot) {
            $GameRoot = (Read-Host '未找到饥荒联机版，请粘贴含 bin64 的游戏根目录路径，直接回车取消').Trim().Trim('"')
            if (!$GameRoot) { '已取消。'; return }
        }
    } else {
        $GameRoot = Join-Path $PSScriptRoot '..\..'
    }
}
$GameRoot = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($GameRoot)
if (!(Test-DstRoot $GameRoot)) {
    throw '找不到 64 位客户端，请检查游戏根目录。Use -GameRoot to specify the directory containing bin64.'
}
if ($AutoDetect) { "游戏目录  $GameRoot" }
$bin = Join-Path $GameRoot 'bin64'
$client = Join-Path $bin 'dontstarve_steam_x64.exe'
$target = Join-Path $bin 'dbghelp.dll'
$source = Join-Path $PSScriptRoot 'dbghelp.dll'
if (!(Test-Path -LiteralPath $source -PathType Leaf)) {
    $source = Join-Path $PSScriptRoot 'build\dbghelp.dll'
}
if (!(Test-Path -LiteralPath $source -PathType Leaf)) {
    throw '缺少 DLL，请完整解压发布包。Missing DLL. Build the project or extract the full release package.'
}
if ([IO.Path]::GetFullPath($target) -eq [IO.Path]::GetFullPath($source)) {
    throw '请将整个发布包解压到 bin64 以外的目录。Extract outside bin64.'
}
$hash = (Get-FileHash -LiteralPath $source -Algorithm SHA256).Hash
$present = Test-Path -LiteralPath $target
if ($present) {
    $item = Get-Item -LiteralPath $target -Force
    if ($item.PSIsContainer -or ($item.Attributes -band [IO.FileAttributes]::ReparsePoint) -or
        (Get-FileHash -LiteralPath $target -Algorithm SHA256).Hash -ne $hash) {
        throw "Different dbghelp.dll found at $target. 检测到其他版本或插件，请先用原安装包卸载。未更改文件。"
    }
}
if ($Action -eq 'Status') {
    if ($present) { "Installed: $target" } else { "Not installed: $target" }
    return
}
if ($Action -eq 'Uninstall') {
    if ($present) {
        Remove-Item -LiteralPath $target
        "卸载成功  $target"
    } else { '插件未安装，无需卸载。' }
    return
}
$expected = 'F1108EB4EDC53479D838B67F858B0BF9B3F6495A3F84C0E550249714BBEB63F9'
if ((Get-FileHash -LiteralPath $client -Algorithm SHA256).Hash -ne $expected) {
    throw 'Unsupported client. 此安装包仅适用于饥荒联机版 Win64 版本 768513。'
}
if ($present) { '此版本已安装，无需重复操作。'; return }
[IO.File]::Copy($source, $target, $false)
"安装成功，可从 Steam 启动游戏。  $target"
