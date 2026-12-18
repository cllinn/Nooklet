[CmdletBinding()]
param(
    [string]$Directory = (Join-Path $PSScriptRoot '..\.cache\mail-inference'),
    [string]$Proxy
)

$ErrorActionPreference = 'Stop'
$version = 'b13435'
$root = [IO.Path]::GetFullPath($Directory, (Get-Location).Path)
[void][IO.Directory]::CreateDirectory($root)
$arguments = @('--fail', '--silent', '--show-error', '--location', '--retry', '3', '--connect-timeout', '20')
if ($Proxy) { $arguments += @('--proxy', $Proxy) }

function Get-VerifiedFile([string]$Url, [string]$Name, [string]$Expected) {
    $file = Join-Path $root $Name
    if ((Test-Path -LiteralPath $file) -and (Get-FileHash -LiteralPath $file).Hash -eq $Expected) {
        return $file
    }
    $partial = "$file.part"
    & curl.exe @arguments --continue-at - --output $partial $Url
    if ($LASTEXITCODE -ne 0) { throw "Download failed for $Name. Run the setup again to resume." }
    if ((Get-FileHash -LiteralPath $partial -Algorithm SHA256).Hash -ne $Expected) {
        throw "SHA-256 mismatch for $Name. Remove the partial file before retrying."
    }
    Move-Item -LiteralPath $partial -Destination $file -Force
    return $file
}

$zipName = "llama-$version-bin-win-vulkan-x64.zip"
$zip = Get-VerifiedFile "https://github.com/ggml-org/llama.cpp/releases/download/$version/$zipName" $zipName '3944d9c22ea564b768eff65086dd701686912b9d4c4f88306dff6fe9c35fffc4'
$runtime = Join-Path $root "llama-$version-vulkan"
if (-not (Test-Path -LiteralPath (Join-Path $runtime 'llama-server.exe'))) {
    Expand-Archive -LiteralPath $zip -DestinationPath $runtime -Force
}

$modelUrl = 'https://huggingface.co/unsloth/Qwen3.5-2B-GGUF/resolve/f6d5376be1edb4d416d56da11e5397a961aca8ae/Qwen3.5-2B-Q4_K_M.gguf'
$null = Get-VerifiedFile $modelUrl 'Qwen3.5-2B-Q4_K_M.gguf' 'aaf42c8b7c3cab2bf3d69c355048d4a0ee9973d48f16c731c0520ee914699223'
$templateUrl = 'https://huggingface.co/Qwen/Qwen3.5-2B/raw/15852e8c16360a2fea060d615a32b45270f8a8fc/chat_template.jinja'
$null = Get-VerifiedFile $templateUrl 'chat_template.jinja' '273d8e0e683b885071fb17e08d71e5f2a5ddfb5309756181681de4f5a1822d80'

& (Join-Path $runtime 'llama-server.exe') --list-devices
if ($LASTEXITCODE -ne 0) { throw 'llama-server could not list devices.' }
