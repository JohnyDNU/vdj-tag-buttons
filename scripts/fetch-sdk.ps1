# Downloads the VirtualDJ 8 plugin SDK headers into sdk/, after checking the
# archive against its known SHA-256. Windows PowerShell 5.1 or PowerShell 7.
# The headers are (c) Atomix Productions and are not committed to this
# repository. Same steps as fetch-sdk.sh.
#   -Force  download again even if the headers are already there
param([switch]$Force)
$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'

$url = 'https://www.virtualdj.com/developers/VirtualDJ8_SDK_20211003.zip'
$sha256 = '77c23717509838f518d3176b088b97e8242ce357c2d78ce851d70386ae9f341e'
$headers = 'vdjPlugin8.h', 'vdjDsp8.h', 'vdjVideo8.h'
$sdkDir = Join-Path (Split-Path -Parent $PSScriptRoot) 'sdk'

$missing = @($headers | Where-Object { -not (Test-Path (Join-Path $sdkDir $_)) })
if (-not $Force -and $missing.Count -eq 0) {
    Write-Host "SDK headers are already in $sdkDir (-Force downloads them again)."
    exit 0
}

# Windows PowerShell 5.1 may not offer TLS 1.2 by default.
[Net.ServicePointManager]::SecurityProtocol =
    [Net.ServicePointManager]::SecurityProtocol -bor [Net.SecurityProtocolType]::Tls12

$work = Join-Path ([IO.Path]::GetTempPath()) ('vdj-sdk-' + [guid]::NewGuid())
New-Item -ItemType Directory $work | Out-Null
try {
    $zip = Join-Path $work 'sdk.zip'
    Invoke-WebRequest -Uri $url -OutFile $zip -UseBasicParsing
    $actual = (Get-FileHash $zip -Algorithm SHA256).Hash.ToLowerInvariant()
    if ($actual -ne $sha256) {
        throw "SDK archive checksum mismatch: expected $sha256, got $actual"
    }
    $files = Join-Path $work 'files'
    Expand-Archive -Path $zip -DestinationPath $files
    New-Item -ItemType Directory -Force $sdkDir | Out-Null
    # Only the known headers, nothing else from the archive.
    foreach ($header in $headers) {
        Copy-Item (Join-Path $files $header) $sdkDir -Force
        Write-Host "SDK header: $header"
    }
} finally {
    Remove-Item -Recurse -Force $work -ErrorAction SilentlyContinue
}
