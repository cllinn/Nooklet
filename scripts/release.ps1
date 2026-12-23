[CmdletBinding()]
param(
    [string]$OutputDirectory = (Join-Path $PSScriptRoot '..\dist'),
    [switch]$DesktopSmoke,
    [ValidateRange(1,300)][int]$IdleSeconds = 10
)
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
Add-Type -AssemblyName System.IO.Compression.FileSystem
$root = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$version = (Get-Content -LiteralPath (Join-Path $root 'VERSION') -Raw).Trim()
if ($version -notmatch '^\d+\.\d+\.\d+$') { throw 'VERSION must contain one x.y.z version.' }
$tag = "v$version"
$name = "Nooklet-$tag"
$package = "$name-windows-x64"
$sourceName = "$name-source"
$destination = [IO.Path]::GetFullPath($OutputDirectory, (Get-Location).Path)
$work = Join-Path $root ('build\release-' + [Guid]::NewGuid().ToString('N').Substring(0,8))
[void][IO.Directory]::CreateDirectory($work)

# Export exactly the tracked files, then build from the exported tree.
$dirty = git -C $root status --porcelain
if ($LASTEXITCODE -ne 0 -or $dirty) { throw 'Commit the release tree first. This script packages a clean Git HEAD.' }
$revision = git -C $root rev-parse HEAD
if ($LASTEXITCODE -ne 0) { throw 'Missing Git HEAD.' }
$existingTag = git -C $root tag --list $tag
if ($LASTEXITCODE -ne 0) { throw 'Unable to read Git tags.' }
if ($existingTag) {
    $tagCommit = git -C $root rev-list -n 1 $tag
    if ($tagCommit -ne $revision) { throw "Tag $tag belongs to another commit." }
}
$sourceZip = Join-Path $work "$sourceName.zip"
git -C $root archive --format=zip "--prefix=$sourceName/" "--output=$sourceZip" $revision
if ($LASTEXITCODE) { throw 'Source export failed.' }
[IO.Compression.ZipFile]::ExtractToDirectory($sourceZip,$work)
$src = Join-Path $work $sourceName
$bin = Join-Path $work 'bin'
& (Join-Path $src 'scripts\build.ps1') -BuildDir $bin -Configuration Release
if ($LASTEXITCODE) { throw 'Release build failed.' }

$stage = Join-Path $work $package
[void][IO.Directory]::CreateDirectory($stage)
$files = @(
    'LICENSE','README.md','CHANGELOG.md','CONTRIBUTING.md','VERSION',
    'docs\guide.md','docs\cli.md','docs\screenshots\hover.png','docs\screenshots\editor.png',
    'docs\screenshots\settings.png','docs\screenshots\archive.png','docs\screenshots\calendar.png',
    'docs\screenshots\dock-demo.gif',
    'skills\nooklet-tasks\SKILL.md','skills\nooklet-tasks\agents\openai.yaml',
    'scripts\install-skill.ps1','scripts\mail-inbox.py','scripts\mail_inbox_ui.py','scripts\setup-mail-inference.ps1',
    'scripts\local_model.py','scripts\selection_task.py',
    'docs\mail.md'
)
foreach ($file in $files) {
    $to = Join-Path $stage $file
    [void][IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($to))
    Copy-Item -LiteralPath (Join-Path $src $file) -Destination $to
}
foreach ($exe in @('NookletDesktop.exe','nooklet.exe')) {
    Copy-Item -LiteralPath (Join-Path $bin $exe) -Destination $stage
}
Set-Content -LiteralPath (Join-Path $stage 'REVISION') -Value $revision -Encoding ascii
$archive = Join-Path $work "$package.zip"
[IO.Compression.ZipFile]::CreateFromDirectory($stage,$archive,[IO.Compression.CompressionLevel]::Optimal,$true)
$unpack = Join-Path $work 'verified'
[IO.Compression.ZipFile]::ExtractToDirectory($archive,$unpack)
$verified = Join-Path $unpack $package
$cli = Join-Path $verified 'nooklet.exe'
$reportedVersion = & $cli --version
if ($LASTEXITCODE -or $reportedVersion -ne $version) { throw 'CLI version mismatch.' }
if ((Get-Item -LiteralPath (Join-Path $verified 'NookletDesktop.exe')).VersionInfo.ProductVersion -ne $version) {
    throw 'GUI version mismatch.'
}
$skillTest = Join-Path $work 'test-skills'
& (Join-Path $verified 'scripts\install-skill.ps1') -SkillsDirectory $skillTest
$installed = Join-Path $skillTest 'nooklet-tasks\bin\nooklet.exe'
if ((Get-FileHash -LiteralPath $installed).Hash -ne (Get-FileHash -LiteralPath $cli).Hash) {
    throw 'Packaged skill does not have a matching CLI.'
}
$python = Get-Command python.exe -ErrorAction SilentlyContinue
if ($python) {
    & $python.Source (Join-Path $src 'tests\cli_tests.py') $installed
    if ($LASTEXITCODE) { throw 'Installed CLI tests failed.' }
}
if ($DesktopSmoke) {
    & (Join-Path $bin 'windows_smoke.exe') $verified $IdleSeconds
    if ($LASTEXITCODE) { throw 'Unpacked desktop checks failed.' }
}

# Publish only after all checks. Move older versions out of the current release directory.
[void][IO.Directory]::CreateDirectory($destination)
$deprecated = Join-Path $destination '废弃'
$currentVersion = [version]$version
foreach ($entry in Get-ChildItem -LiteralPath $destination -Force) {
    if ($entry.Name -match '^Nooklet-v(?<version>\d+\.\d+\.\d+)(?:-|$)' -and
        ([version]$Matches.version) -lt $currentVersion) {
        [void][IO.Directory]::CreateDirectory($deprecated)
        Move-Item -LiteralPath $entry.FullName -Destination (Join-Path $deprecated $entry.Name) -Force
    }
}
$hashes = foreach ($artifact in @($archive,$sourceZip)) {
    $hash = (Get-FileHash -Algorithm SHA256 -LiteralPath $artifact).Hash.ToLowerInvariant()
    $fileName = [IO.Path]::GetFileName($artifact)
    Copy-Item -LiteralPath $artifact -Destination (Join-Path $destination $fileName) -Force
    "$hash  $fileName"
}
Set-Content -LiteralPath (Join-Path $destination "$name-SHA256SUMS.txt") -Value $hashes -Encoding ascii
Write-Host "Verified $tag from $revision"
Write-Host "Release files in $destination"
$hashes
