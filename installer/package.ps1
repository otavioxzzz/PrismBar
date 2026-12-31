[CmdletBinding()]
param(
    [string]$Version = '0.1.0',

    [ValidateSet('win-x64')]
    [string]$Runtime = 'win-x64',

    [string]$PublishDirectory
)

$ErrorActionPreference = 'Stop'
$repoRoot = Split-Path -Parent $PSScriptRoot
$artifactsDirectory = Join-Path $repoRoot 'artifacts'

if ([string]::IsNullOrWhiteSpace($PublishDirectory)) {
    $PublishDirectory = Join-Path $artifactsDirectory "publish\$Runtime"
}

$requiredFiles = @(
    'PrismBar.exe',
    'PrismBar.pri',
    'PrismBar.Core.dll',
    'PrismBar.XamlTap.dll',
    'Assets\PrismBar.ico'
)

foreach ($relativePath in $requiredFiles) {
    $fullPath = Join-Path $PublishDirectory $relativePath
    if (-not (Test-Path -LiteralPath $fullPath)) {
        throw "Missing required publish file '$fullPath'. Run installer/build.ps1 first."
    }
}

$licensePath = Join-Path $repoRoot 'LICENSE'
if (-not (Test-Path -LiteralPath $licensePath)) {
    throw "Missing license file '$licensePath'."
}

New-Item -ItemType Directory -Force -Path $artifactsDirectory | Out-Null
$packagePath = Join-Path $artifactsDirectory "PrismBar-$Version-$Runtime.zip"
if (Test-Path -LiteralPath $packagePath) {
    Remove-Item -LiteralPath $packagePath -Force
}

$archivePaths = @(Get-ChildItem -LiteralPath $PublishDirectory | Where-Object { $_.Name -notlike '*.old' } | Select-Object -ExpandProperty FullName)
$archivePaths += $licensePath
Compress-Archive -Path $archivePaths -DestinationPath $packagePath -CompressionLevel Optimal

$hash = (Get-FileHash -LiteralPath $packagePath -Algorithm SHA256).Hash.ToLowerInvariant()
$hashPath = "$packagePath.sha256"
"$hash  $(Split-Path -Leaf $packagePath)" | Set-Content -LiteralPath $hashPath -Encoding Ascii

Write-Host "Package: $packagePath"
Write-Host "SHA-256: $hash"
Write-Host "Checksum file: $hashPath"
