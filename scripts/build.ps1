[CmdletBinding()]
param(
    [ValidateSet('Debug', 'Release')][string]$Configuration = 'Release',
    [string]$BuildDir = (Join-Path $PSScriptRoot '..\build'),
    [switch]$SkipTests,
    [switch]$Fresh,
    [switch]$DesktopSmoke,
    [ValidateRange(1,300)][int]$IdleSeconds = 5
)
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

$source = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$locator = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
if (-not (Test-Path -LiteralPath $locator)) { throw 'Install Visual Studio 2022 or later with Desktop development with C++.' }
$vs = & $locator -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $vs) { throw 'Visual C++ x64 build tools were not found.' }
$devShell = Join-Path $vs 'Common7\Tools\Launch-VsDevShell.ps1'
$tools = Join-Path $vs 'Common7\IDE\CommonExtensions\Microsoft\CMake'
$cmake = Join-Path $tools 'CMake\bin\cmake.exe'
$ninja = Join-Path $tools 'Ninja\ninja.exe'
if (-not (Test-Path -LiteralPath $cmake)) { $cmake = (Get-Command cmake.exe).Source }
if (-not (Test-Path -LiteralPath $ninja)) { $ninja = (Get-Command ninja.exe).Source }
$ctest = Join-Path (Split-Path -Parent $cmake) 'ctest.exe'

# Keep Visual Studio's developer environment in this build process.
& $devShell -Arch amd64 -HostArch amd64 -SkipAutomaticLocation -NoLogo
$env:VSLANG = '1033'
$configureOptions = @()
$buildOptions = @()
if ($Fresh) {
    $configureOptions += '--fresh'
    $buildOptions += '--clean-first'
}
& $cmake -S $source -B $BuildDir -G Ninja "-DCMAKE_MAKE_PROGRAM=$ninja" "-DCMAKE_BUILD_TYPE=$Configuration" -DBUILD_TESTING=ON @configureOptions
if ($LASTEXITCODE) { throw 'Configure failed.' }
& $cmake --build $BuildDir --parallel @buildOptions
if ($LASTEXITCODE) { throw 'Build failed.' }
if (-not $SkipTests) {
    & $ctest --test-dir $BuildDir --output-on-failure --no-tests=error
    if ($LASTEXITCODE) { throw 'Tests failed.' }
}
if ($DesktopSmoke) {
    & (Join-Path $BuildDir 'windows_smoke.exe') $BuildDir $IdleSeconds
    if ($LASTEXITCODE) { throw 'Desktop smoke test failed.' }
}
