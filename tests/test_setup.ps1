param([Parameter(Mandatory=$true)][string]$GameRoot)
$ErrorActionPreference = 'Stop'
$env:STARVEJIT_REPORTS = '0'
$installer = Join-Path $PSScriptRoot '..\setup.ps1'
$root = Join-Path ([IO.Path]::GetTempPath()) ("DST Render [test] " + [guid]::NewGuid())
# Exercise setup.ps1 without relying on a release build or loading a DLL.
$script = Join-Path $root 'setup.ps1'
$fixture = Join-Path $root 'dbghelp.dll'
$bin = Join-Path $root 'bin64'
$exe = Join-Path $bin 'dontstarve_steam_x64.exe'
$dll = Join-Path $bin 'dbghelp.dll'
[IO.Directory]::CreateDirectory($bin) | Out-Null
function Test-ExpectedRefusal([string]$Action, [string]$Message) {
    try { & $script $Action -GameRoot $root }
    catch {
        if ($_.Exception.Message.StartsWith($Message)) { return }
        throw
    }
    throw "Expected refusal for $Action"
}
try {
    [IO.File]::Copy($installer, $script)
    [IO.File]::WriteAllText($fixture,'Installer test fixture')
    [IO.File]::WriteAllText($exe,'wrong version')
    Test-ExpectedRefusal Install 'Unsupported client'
    if ([IO.File]::Exists($dll)) { throw 'Wrong build modified' }
    [IO.File]::Copy((Join-Path $GameRoot 'bin64\dontstarve_steam_x64.exe'),$exe,$true)
    [IO.File]::WriteAllText($dll,'other DLL')
    Test-ExpectedRefusal Install 'Different dbghelp'
    Test-ExpectedRefusal Uninstall 'Different dbghelp'
    if ([IO.File]::ReadAllText($dll) -ne 'other DLL') { throw 'Foreign file changed' }
    [IO.File]::Delete($dll)
    & $script Install -GameRoot $root
    & $script Install -GameRoot $root
    if ([IO.File]::ReadAllText($dll) -ne 'Installer test fixture') { throw 'Unexpected installed content' }
    [IO.File]::WriteAllText($exe,'updated version')
    & $script Uninstall -GameRoot $root
    & $script Uninstall -GameRoot $root
    if ([IO.File]::Exists($dll)) { throw 'DLL still present' }
    'Installer tests passed'
} finally {
    [IO.File]::Delete($dll)
    [IO.File]::Delete($exe)
    [IO.File]::Delete($fixture)
    [IO.File]::Delete($script)
    [IO.Directory]::Delete($bin)
    [IO.Directory]::Delete($root)
}
