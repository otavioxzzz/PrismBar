[CmdletBinding()]
param(
    [string]$Version = '0.1.1',

    [ValidateSet('win-x64')]
    [string]$Runtime = 'win-x64',

    [string]$PublishDirectory,

    [string]$IsccPath
)

$ErrorActionPreference = 'Stop'
$repoRoot = Split-Path -Parent $PSScriptRoot
$artifactsDirectory = Join-Path $repoRoot 'artifacts'
$issPath = Join-Path $PSScriptRoot 'PrismBar.iss'
$minimumInnoVersion = [version]'6.6.0'

if ([string]::IsNullOrWhiteSpace($PublishDirectory)) {
    $PublishDirectory = Join-Path $artifactsDirectory "publish\$Runtime"
}
$PublishDirectory = [System.IO.Path]::GetFullPath($PublishDirectory)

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

if (-not (Test-Path -LiteralPath $issPath)) {
    throw "Installer script not found at '$issPath'."
}

function Get-InnoSetupVersion {
    param([Parameter(Mandatory = $true)][string]$CompilerPath)

    $installDirectory = Split-Path -Parent $CompilerPath
    $uninstallRoots = @(
        'HKCU:\SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall',
        'HKLM:\SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall',
        'HKLM:\SOFTWARE\WOW6432Node\Microsoft\Windows\CurrentVersion\Uninstall'
    )
    foreach ($root in $uninstallRoots) {
        if (-not (Test-Path -LiteralPath $root)) {
            continue
        }
        foreach ($key in Get-ChildItem -LiteralPath $root -ErrorAction SilentlyContinue) {
            $props = Get-ItemProperty -LiteralPath $key.PSPath -ErrorAction SilentlyContinue
            if ($null -eq $props -or [string]::IsNullOrWhiteSpace($props.InstallLocation) -or [string]::IsNullOrWhiteSpace($props.DisplayVersion)) {
                continue
            }
            $location = ([string]$props.InstallLocation).Trim().Trim('"').TrimEnd('\')
            if ($location.Equals($installDirectory.TrimEnd('\'), [System.StringComparison]::OrdinalIgnoreCase)) {
                try {
                    return [version]$props.DisplayVersion
                }
                catch {
                }
            }
        }
    }

    $whatsNew = Join-Path $installDirectory 'whatsnew.htm'
    if (Test-Path -LiteralPath $whatsNew) {
        $match = [regex]::Match((Get-Content -LiteralPath $whatsNew -Raw), '<span class="ver">\s*([0-9]+\.[0-9]+(?:\.[0-9]+)?)')
        if ($match.Success) {
            try {
                return [version]$match.Groups[1].Value
            }
            catch {
            }
        }
    }

    return $null
}

function Find-InnoSetupCompiler {
    if (-not [string]::IsNullOrWhiteSpace($IsccPath)) {
        if (Test-Path -LiteralPath $IsccPath) {
            return (Resolve-Path -LiteralPath $IsccPath).Path
        }
        throw "The specified ISCC.exe path does not exist: $IsccPath"
    }

    $command = Get-Command 'iscc.exe' -ErrorAction SilentlyContinue
    if ($command) {
        return $command.Source
    }

    $candidates = @()
    if (-not [string]::IsNullOrWhiteSpace($env:LOCALAPPDATA)) {
        $candidates += Join-Path $env:LOCALAPPDATA 'Programs\Inno Setup 6\ISCC.exe'
    }
    if (-not [string]::IsNullOrWhiteSpace(${env:ProgramFiles(x86)})) {
        $candidates += Join-Path ${env:ProgramFiles(x86)} 'Inno Setup 6\ISCC.exe'
    }
    if (-not [string]::IsNullOrWhiteSpace($env:ProgramFiles)) {
        $candidates += Join-Path $env:ProgramFiles 'Inno Setup 6\ISCC.exe'
    }

    $uninstallRoots = @(
        'HKCU:\SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall',
        'HKLM:\SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall',
        'HKLM:\SOFTWARE\WOW6432Node\Microsoft\Windows\CurrentVersion\Uninstall'
    )
    foreach ($root in $uninstallRoots) {
        if (-not (Test-Path -LiteralPath $root)) {
            continue
        }
        foreach ($key in Get-ChildItem -LiteralPath $root -ErrorAction SilentlyContinue) {
            $props = Get-ItemProperty -LiteralPath $key.PSPath -ErrorAction SilentlyContinue
            if ($null -eq $props -or [string]::IsNullOrWhiteSpace($props.InstallLocation)) {
                continue
            }
            $location = ([string]$props.InstallLocation).Trim().Trim('"').TrimEnd('\')
            if ([string]::IsNullOrWhiteSpace($location)) {
                continue
            }
            try {
                $candidates += Join-Path $location 'ISCC.exe'
            }
            catch {
            }
        }
    }

    foreach ($candidate in ($candidates | Select-Object -Unique)) {
        if (Test-Path -LiteralPath $candidate) {
            return (Resolve-Path -LiteralPath $candidate).Path
        }
    }

    return $null
}

function Install-InnoSetupWithWinget {
    $winget = Get-Command 'winget.exe' -ErrorAction SilentlyContinue
    if (-not $winget) {
        throw "ISCC.exe (Inno Setup 6.6+) was not found and winget is unavailable. Install Inno Setup manually or run 'winget install JRSoftware.InnoSetup'."
    }

    Write-Host '==> Inno Setup not found; installing JRSoftware.InnoSetup via winget'
    & $winget.Source install --id JRSoftware.InnoSetup --exact --silent --accept-package-agreements --accept-source-agreements --disable-interactivity
    if ($LASTEXITCODE -ne 0) {
        throw "winget failed to install JRSoftware.InnoSetup (exit code $LASTEXITCODE)."
    }
}

$iscc = Find-InnoSetupCompiler
if (-not $iscc) {
    Install-InnoSetupWithWinget
    $iscc = Find-InnoSetupCompiler
}
if (-not $iscc) {
    throw 'ISCC.exe was not found after installing Inno Setup.'
}

$innoVersion = Get-InnoSetupVersion -CompilerPath $iscc
if ($null -ne $innoVersion -and $innoVersion -lt $minimumInnoVersion) {
    throw "Inno Setup $innoVersion found at '$iscc', but version $minimumInnoVersion or newer is required."
}

$numericParts = @()
foreach ($part in $Version.Split('.')) {
    if ($part -notmatch '^\d+$') {
        throw "Version '$Version' must contain only numeric dot-separated components."
    }
    $numericParts += [int]$part
}
while ($numericParts.Count -lt 4) {
    $numericParts += 0
}
$versionNumeric = ($numericParts[0..3] -join '.')

New-Item -ItemType Directory -Force -Path $artifactsDirectory | Out-Null
$packageName = "PrismBar-$Version-$Runtime-Setup.exe"
$packagePath = Join-Path $artifactsDirectory $packageName
$hashPath = "$packagePath.sha256"
foreach ($path in @($packagePath, $hashPath)) {
    if (Test-Path -LiteralPath $path) {
        Remove-Item -LiteralPath $path -Force
    }
}

Write-Host "==> Compiling installer with $iscc"
if ($null -ne $innoVersion) {
    Write-Host "    Inno Setup version: $innoVersion"
}

& $iscc `
    "/DMyAppVersion=$Version" `
    "/DMyVersionNumeric=$versionNumeric" `
    "/DPublishDir=$PublishDirectory" `
    $issPath
if ($LASTEXITCODE -ne 0) {
    throw "ISCC failed with exit code $LASTEXITCODE."
}

if (-not (Test-Path -LiteralPath $packagePath)) {
    throw "Expected installer was not generated: '$packagePath'."
}

$hash = (Get-FileHash -LiteralPath $packagePath -Algorithm SHA256).Hash.ToLowerInvariant()
"$hash  $packageName" | Set-Content -LiteralPath $hashPath -Encoding Ascii

Write-Host "Package: $packagePath"
Write-Host "SHA-256: $hash"
Write-Host "Checksum file: $hashPath"
