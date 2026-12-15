[CmdletBinding(SupportsShouldProcess)]
param(
    [string]$SkillsDirectory,
    [string]$CliPath,
    [switch]$Update
)
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
$root = Split-Path -Parent $PSScriptRoot
$source = Join-Path $root 'skills\nooklet-tasks'
if (-not $SkillsDirectory) {
    $codex = if ($env:CODEX_HOME) { $env:CODEX_HOME } else { Join-Path $HOME '.codex' }
    $SkillsDirectory = Join-Path $codex 'skills'
}
if (-not $CliPath) {
    $CliPath = Join-Path $root 'nooklet.exe'
    if (-not (Test-Path -LiteralPath $CliPath -PathType Leaf)) {
        $CliPath = Join-Path $root 'build\nooklet.exe'
    }
}
if (-not (Test-Path -LiteralPath $CliPath -PathType Leaf)) { throw 'Build or extract nooklet.exe first.' }
$target = Join-Path $SkillsDirectory 'nooklet-tasks'
if ((Test-Path -LiteralPath $target) -and -not $Update) {
    throw "Already installed at $target. Use -Update to replace the supplied files."
}
if ($PSCmdlet.ShouldProcess($target, 'Install Nooklet skill and CLI')) {
    foreach ($dir in @($target, (Join-Path $target 'agents'), (Join-Path $target 'bin'))) {
        [void][System.IO.Directory]::CreateDirectory($dir)
    }
    foreach ($file in @('SKILL.md', 'agents\openai.yaml')) {
        Copy-Item -LiteralPath (Join-Path $source $file) -Destination (Join-Path $target $file) -Force
    }
    Copy-Item -LiteralPath $CliPath -Destination (Join-Path $target 'bin\nooklet.exe') -Force
    Copy-Item -LiteralPath (Join-Path $root 'LICENSE') -Destination (Join-Path $target 'LICENSE') -Force
    Write-Host "Installed at $target. Open a new Codex session to use the skill."
}
