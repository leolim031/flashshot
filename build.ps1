# Screenshot Ultra build script: MSVC directly, no CMake.
#   .\build.ps1          Release build -> build\screenshot_ultra.exe
#   .\build.ps1 -Dbg     Debug build   -> build\screenshot_ultra_d.exe
#   .\build.ps1 -Test    Build and run the logic unit tests
param([switch]$Test, [switch]$Dbg)
$ErrorActionPreference = 'Stop'
$root = $PSScriptRoot

if (-not $env:VSCMD_VER) {
    $vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
    if (-not (Test-Path $vswhere)) { throw 'vswhere.exe not found: install Visual Studio with the C++ workload.' }
    $vs = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
    if (-not $vs) { throw 'No Visual Studio installation with MSVC x64 tools found.' }
    $vcvars = Join-Path $vs 'VC\Auxiliary\Build\vcvars64.bat'
    cmd /c "`"$vcvars`" >nul 2>&1 && set" | ForEach-Object {
        if ($_ -match '^([^=]+)=(.*)$') { Set-Item -Path "Env:$($Matches[1])" -Value $Matches[2] }
    }
}

$out = Join-Path $root 'build'
$common = @('/nologo', '/std:c++20', '/utf-8', '/W4', '/EHsc', '/permissive-',
            '/DUNICODE', '/D_UNICODE', '/DNOMINMAX', '/DWIN32_LEAN_AND_MEAN', "/I$root\src")
$libs = @('user32.lib', 'gdi32.lib', 'shell32.lib', 'ole32.lib', 'oleaut32.lib', 'advapi32.lib', 'shcore.lib',
          'd2d1.lib', 'd3d11.lib', 'dxgi.lib', 'dwrite.lib', 'windowscodecs.lib', 'dwmapi.lib', 'dcomp.lib',
          'imm32.lib', 'comctl32.lib', 'shlwapi.lib', 'uuid.lib', 'dxguid.lib', 'windowsapp.lib')

if ($Test) {
    $obj = Join-Path $out 'obj_test'
    New-Item -ItemType Directory -Force $obj | Out-Null
    $srcs = @("$root\tests\logic_tests.cpp") + (Get-Content "$root\tests\sources.txt" | Where-Object { $_.Trim() } | ForEach-Object { Join-Path $root $_.Trim() })
    $exe = Join-Path $out 'logic_tests.exe'
    & cl @common /Od /MT /MP "/Fo$obj\" "/Fe$exe" @srcs /link /SUBSYSTEM:CONSOLE @libs
    if ($LASTEXITCODE -ne 0) { throw 'test build failed' }
    & $exe
    if ($LASTEXITCODE -ne 0) { throw 'tests failed' }
    return
}

if ($Dbg) {
    $obj = Join-Path $out 'obj_d'; $exe = Join-Path $out 'screenshot_ultra_d.exe'
    $opt = @('/Od', '/Zi', '/MTd', '/D_DEBUG', "/Fd$obj\vc.pdb"); $lopt = @('/DEBUG')
} else {
    $obj = Join-Path $out 'obj'; $exe = Join-Path $out 'screenshot_ultra.exe'
    $opt = @('/O2', '/GL', '/Gy', '/Gw', '/MT', '/DNDEBUG'); $lopt = @('/LTCG', '/OPT:REF', '/OPT:ICF')
}
New-Item -ItemType Directory -Force $obj | Out-Null

# A running instance locks the exe; stop only instances started from this build output.
Get-Process -ErrorAction SilentlyContinue | Where-Object { $_.Path -eq $exe } | ForEach-Object {
    $_ | Stop-Process -Force; $_.WaitForExit(3000) | Out-Null
}

$pch = Join-Path $obj 'common.pch'
& cl @common @opt /c /Yccommon.h "/Fp$pch" "/Fo$obj\" "$root\src\common.cpp"
if ($LASTEXITCODE -ne 0) { throw 'pch build failed' }

$srcs = Get-ChildItem (Join-Path $root 'src') -Recurse -Filter *.cpp | Where-Object { $_.Name -ne 'common.cpp' } | ForEach-Object { $_.FullName }
& cl @common @opt /c /MP /Yucommon.h "/Fp$pch" "/Fo$obj\" @srcs
if ($LASTEXITCODE -ne 0) { throw 'compile failed' }

$res = @()
$rc = Join-Path $root 'res\app.rc'
if (Test-Path $rc) {
    $resOut = Join-Path $obj 'app.res'
    & rc /nologo "/fo$resOut" $rc
    if ($LASTEXITCODE -ne 0) { throw 'rc failed' }
    $res = @($resOut)
}

$objs = Get-ChildItem $obj -Filter *.obj | ForEach-Object { $_.FullName }
& link /nologo @lopt /SUBSYSTEM:WINDOWS /MANIFEST:EMBED "/MANIFESTINPUT:$root\res\app.manifest" "/OUT:$exe" @objs @res @libs
if ($LASTEXITCODE -ne 0) { throw 'link failed' }
Write-Host "OK  $exe"
