#requires -Version 7
<#
Reproducible release package for SCHLAG.

Builds out/SCHLAG-<version>-win64.zip from the Release artifacts and the
files that ship with the release:

  SCHLAG.vst3/...                          (from build)
  SCHLAG.clap                              (from build-clap)
  SCHLAG.exe                               (Standalone, from build)
  README.md
  LICENSE
  NOTICE.md
  engine/firmware/LICENSE
  engine/firmware/NOTICE.md
  docs/SCHLAG-Manual.md
  presets/TR-Patches/Instructions.txt

Usage:
  pwsh tools/release.ps1
  pwsh tools/release.ps1 -Version 1.1.4 -BuildDir build -ClapBuildDir build-clap
  pwsh tools/release.ps1 -SkipClap       # VST3 + Standalone only

The script prints the archive size and SHA-256. It does not build anything;
build SCHLAG_VST3 and SCHLAG_Standalone in build/ and SCHLAG_CLAP in
build-clap/ (-DSCHLAG_CLAP=ON) first.
#>
param(
    [string]$Version = '',
    [string]$BuildDir = 'build',
    [string]$ClapBuildDir = 'build-clap',
    [string]$OutFile = '',
    [switch]$SkipClap
)

$ErrorActionPreference = 'Stop'

$repo = Split-Path -Parent $PSScriptRoot
Set-Location $repo

function Fail([string]$message) {
    Write-Host "release: FAIL - $message"
    exit 1
}

if ([string]::IsNullOrWhiteSpace($Version)) {
    $cmakeFile = Join-Path $repo 'CMakeLists.txt'
    $match = Select-String -Path $cmakeFile -Pattern 'project\s*\(\s*\w+\s+VERSION\s+([0-9]+\.[0-9]+\.[0-9]+)' |
        Select-Object -First 1
    if ($null -eq $match) {
        Fail 'could not read SCHLAG VERSION from CMakeLists.txt (pass -Version)'
    }
    $Version = $match.Matches[0].Groups[1].Value
}

if ([string]::IsNullOrWhiteSpace($OutFile)) {
    $OutFile = Join-Path $repo "out\SCHLAG-$Version-win64.zip"
} elseif (-not [System.IO.Path]::IsPathRooted($OutFile)) {
    $OutFile = Join-Path $repo $OutFile
}

$vst3Source = Join-Path $repo "$BuildDir\SCHLAG_artefacts\Release\VST3\SCHLAG.vst3"
$clapSource = Join-Path $repo "$ClapBuildDir\SCHLAG_artefacts\Release\CLAP\SCHLAG.clap"
$standaloneSource = Join-Path $repo "$BuildDir\SCHLAG_artefacts\Release\Standalone\SCHLAG.exe"

$requiredFiles = @(
    @{ Source = (Join-Path $repo 'README.md'); Name = 'README.md' },
    @{ Source = (Join-Path $repo 'LICENSE'); Name = 'LICENSE' },
    @{ Source = (Join-Path $repo 'NOTICE.md'); Name = 'NOTICE.md' },
    @{ Source = (Join-Path $repo 'engine\firmware\LICENSE'); Name = 'engine\firmware\LICENSE' },
    @{ Source = (Join-Path $repo 'engine\firmware\NOTICE.md'); Name = 'engine\firmware\NOTICE.md' },
    @{ Source = (Join-Path $repo 'docs\SCHLAG-Manual.md'); Name = 'docs\SCHLAG-Manual.md' },
    @{ Source = (Join-Path $repo 'presets\TR-Patches\Instructions.txt'); Name = 'presets\TR-Patches\Instructions.txt' }
)

if (-not (Test-Path -LiteralPath $vst3Source)) {
    Fail "VST3 bundle not found: $vst3Source (build SCHLAG_VST3 first)"
}

if (-not $SkipClap -and -not (Test-Path -LiteralPath $clapSource)) {
    Fail "CLAP binary not found: $clapSource (build SCHLAG_CLAP first, or pass -SkipClap)"
}

if (-not (Test-Path -LiteralPath $standaloneSource)) {
    Fail "Standalone not found: $standaloneSource (build SCHLAG_Standalone first)"
}

foreach ($entry in $requiredFiles) {
    if (-not (Test-Path -LiteralPath $entry.Source)) {
        Fail "required file not found: $($entry.Source)"
    }
}

$outDir = Split-Path -Parent $OutFile
if (-not [string]::IsNullOrWhiteSpace($outDir)) {
    New-Item -ItemType Directory -Force -Path $outDir | Out-Null
}

$staging = Join-Path ([System.IO.Path]::GetTempPath()) ("schlag-release-" + [System.Guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Force -Path $staging | Out-Null

try {
    foreach ($entry in $requiredFiles) {
        $destination = Join-Path $staging $entry.Name
        $parent = Split-Path -Parent $destination
        if (-not [string]::IsNullOrWhiteSpace($parent)) {
            New-Item -ItemType Directory -Force -Path $parent | Out-Null
        }
        Copy-Item -LiteralPath $entry.Source -Destination $destination
    }

    Copy-Item -LiteralPath $vst3Source -Destination (Join-Path $staging 'SCHLAG.vst3') -Recurse
    if (-not $SkipClap) {
        Copy-Item -LiteralPath $clapSource -Destination (Join-Path $staging 'SCHLAG.clap')
    }
    Copy-Item -LiteralPath $standaloneSource -Destination (Join-Path $staging 'SCHLAG.exe')

    if (Test-Path -LiteralPath $OutFile) {
        Remove-Item -LiteralPath $OutFile -Force
    }

    Add-Type -AssemblyName System.IO.Compression.FileSystem
    [System.IO.Compression.ZipFile]::CreateFromDirectory(
        $staging, $OutFile, [System.IO.Compression.CompressionLevel]::Optimal, $false)

    $zip = [System.IO.Compression.ZipFile]::OpenRead($OutFile)
    try {
        $entryCount = $zip.Entries.Count
        if ($entryCount -lt 9) {
            Fail "archive has only $entryCount entries"
        }
    } finally {
        $zip.Dispose()
    }

    $hash = (Get-FileHash -LiteralPath $OutFile -Algorithm SHA256).Hash
    $size = (Get-Item -LiteralPath $OutFile).Length
    Write-Host "release: wrote $OutFile"
    Write-Host "release: $Version, $size bytes, SHA-256 $hash"
} finally {
    Remove-Item -Recurse -Force $staging -ErrorAction SilentlyContinue
}
