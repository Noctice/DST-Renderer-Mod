param([Parameter(Mandatory=$true)][string]$GameRoot)
$ErrorActionPreference = 'Stop'
$env:STARVEJIT_REPORTS = '0'
$script = Join-Path $PSScriptRoot '..\setup.ps1'
$root = Join-Path ([IO.Path]::GetTempPath()) ("DST Render [" + [guid]::NewGuid() + "]")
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
    if (![IO.File]::Exists($dll)) { throw 'Missing DLL' }
    [IO.File]::WriteAllText($exe,'updated version')
    & $script Uninstall -GameRoot $root
    & $script Uninstall -GameRoot $root
    if ([IO.File]::Exists($dll)) { throw 'DLL still present' }
    'Installer tests passed'
} finally {
    [IO.File]::Delete($dll)
    [IO.File]::Delete($exe)
    [IO.Directory]::Delete($bin)
    [IO.Directory]::Delete($root)
}
