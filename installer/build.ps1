[CmdletBinding()]
param(
    [ValidateSet('Debug', 'Release')]
    [string]$Configuration = 'Release',

    [ValidateSet('win-x64')]
    [string]$Runtime = 'win-x64',

    [switch]$SkipNative,
    [switch]$SkipManaged,
    [switch]$SkipTests
)

$ErrorActionPreference = 'Stop'
$repoRoot = Split-Path -Parent $PSScriptRoot
$artifactsDirectory = Join-Path $repoRoot 'artifacts'
$preset = "windows-x64-$($Configuration.ToLowerInvariant())"
$nativeDll = Join-Path $repoRoot "build\$preset\src\PrismBar.Core\$Configuration\PrismBar.Core.dll"
$publishDirectory = Join-Path $artifactsDirectory "publish\$Runtime"

function Invoke-Checked {
    param(
        [Parameter(Mandatory = $true)][string]$FilePath,
        [Parameter(Mandatory = $true)][string[]]$Arguments
    )

    & $FilePath @Arguments
    if ($LASTEXITCODE -ne 0) {
        throw "Command failed with exit code $LASTEXITCODE`: $FilePath $($Arguments -join ' ')"
    }
}

function Require-Command {
    param([Parameter(Mandatory = $true)][string]$Name)

    if (-not (Get-Command $Name -ErrorAction SilentlyContinue)) {
        throw "Required command '$Name' was not found in PATH."
    }
}

if (-not $SkipNative) {
    Require-Command -Name 'cmake'
    if ([string]::IsNullOrWhiteSpace($env:VCPKG_ROOT)) {
        throw 'VCPKG_ROOT is not set. Clone/bootstrap vcpkg and set VCPKG_ROOT before building the native core.'
    }

    Write-Host "==> Configuring native core ($preset)"
    Invoke-Checked -FilePath 'cmake' -Arguments @('--preset', $preset)

    Write-Host "==> Building native core ($Configuration)"
    Invoke-Checked -FilePath 'cmake' -Arguments @('--build', '--preset', $preset)

    if (-not $SkipTests) {
        Write-Host '==> Running native tests'
        Invoke-Checked -FilePath 'ctest' -Arguments @('--preset', $preset)
    }
}

if (-not $SkipManaged) {
    Require-Command -Name 'dotnet'

    if (-not $SkipTests) {
        Write-Host '==> Running contract tests'
        Invoke-Checked -FilePath 'dotnet' -Arguments @(
            'test',
            'tests\PrismBar.Contracts.Tests\PrismBar.Contracts.Tests.csproj',
            '-c', $Configuration,
            '--nologo'
        )
    }

    Write-Host "==> Publishing WinUI 3 app ($Configuration, $Runtime)"
    Invoke-Checked -FilePath 'dotnet' -Arguments @(
        'publish',
        'src\PrismBar.App\PrismBar.App.csproj',
        '-c', $Configuration,
        '-r', $Runtime,
        '--self-contained', 'true',
        '-p:Platform=x64',
        '-o', $publishDirectory,
        '--nologo'
    )

    if (Test-Path -LiteralPath $nativeDll) {
        Copy-Item -LiteralPath $nativeDll -Destination (Join-Path $publishDirectory 'PrismBar.Core.dll') -Force
        $nativePdb = [System.IO.Path]::ChangeExtension($nativeDll, '.pdb')
        if (Test-Path -LiteralPath $nativePdb) {
            Copy-Item -LiteralPath $nativePdb -Destination (Join-Path $publishDirectory 'PrismBar.Core.pdb') -Force
        }
        Write-Host "==> Copied PrismBar.Core.dll into $publishDirectory"
    }
    else {
        Write-Warning "Native core not found at $nativeDll. The published app will require PRISMBAR_CORE_PATH or a manual copy of PrismBar.Core.dll."
    }
}

Write-Host "Build complete. Publish directory: $publishDirectory"
