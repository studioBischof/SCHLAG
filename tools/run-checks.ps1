#requires -Version 7
<#
SCHLAG headless verification pipeline (mirrors the KLANG run-checks flow).

Builds SCHLAGTests and SCHLAGRender unless -SkipBuild is given, then runs the
regression gates, audio-safety matrix and smoke renders. "Silent success,
verbose failure": failed steps print their last output lines.

Usage:
  pwsh tools/run-checks.ps1              # build + full gate suite + audio safety
  pwsh tools/run-checks.ps1 -SkipBuild   # use existing Release binaries
  pwsh tools/run-checks.ps1 -Quick       # shorter audio-safety matrix
  pwsh tools/run-checks.ps1 -SafetyOnly  # only --check-audio-safety
  pwsh tools/run-checks.ps1 -BuildDir build
#>
param(
    [switch]$SkipBuild,
    [switch]$Quick,
    [switch]$SafetyOnly,
    [string]$BuildDir = 'build'
)

$ErrorActionPreference = 'Stop'

$repo = Split-Path -Parent $PSScriptRoot
Set-Location $repo

$buildRoot = if ([System.IO.Path]::IsPathRooted($BuildDir)) { $BuildDir } else { Join-Path $repo $BuildDir }
$renderExe = Join-Path $buildRoot 'SCHLAGRender_artefacts\Release\SCHLAGRender.exe'
$testsExe = Join-Path $buildRoot 'SCHLAGTests_artefacts\Release\SCHLAGTests.exe'

if (-not $SkipBuild) {
    $cmakeCmd = Get-Command cmake -ErrorAction SilentlyContinue
    $cmake = if ($cmakeCmd) { $cmakeCmd.Source } else {
        'C:\Program Files\Microsoft Visual Studio\18\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe'
    }
    if (-not (Test-Path -LiteralPath $cmake)) {
        Write-Host 'run-checks: cmake not found (use -SkipBuild with existing binaries)'
        exit 2
    }

    Write-Host 'run-checks: building SCHLAGTests and SCHLAGRender ...'
    & $cmake --build $buildRoot --config Release --parallel 8 --target SCHLAGTests SCHLAGRender *> $null
    if ($LASTEXITCODE -ne 0) {
        & $cmake --build $buildRoot --config Release --parallel 8 --target SCHLAGTests SCHLAGRender
        Write-Host 'run-checks: BUILD FAILED'
        exit 1
    }
}

if (-not (Test-Path -LiteralPath $renderExe)) {
    Write-Host "run-checks: SCHLAGRender.exe not found: $renderExe"
    exit 2
}
if (-not $SafetyOnly -and -not (Test-Path -LiteralPath $testsExe)) {
    Write-Host "run-checks: SCHLAGTests.exe not found: $testsExe"
    exit 2
}

$tempRoot = Join-Path ([System.IO.Path]::GetTempPath()) ('schlag-checks-' + [Guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $tempRoot -Force | Out-Null

$pass = 0
$fail = 0
$failures = New-Object System.Collections.Generic.List[string]
$sw = [System.Diagnostics.Stopwatch]::StartNew()

function Run-Gate([string]$name, [string]$exe, [string[]]$arguments, [switch]$ShowSummaryLine) {
    $script:lastOut = & $exe @arguments 2>&1
    $code = $LASTEXITCODE
    if ($code -eq 0) {
        $script:pass++
        if ($ShowSummaryLine) {
            $summary = $script:lastOut | Select-Object -Last 1
            Write-Host "run-checks: OK $name ($summary)"
        }
    } else {
        $script:fail++
        $script:failures.Add($name)
        Write-Host "FAIL [$code] $name"
        $script:lastOut | Select-Object -Last 30 | ForEach-Object { Write-Host "    $_" }
    }
}

try {
    $safetyArgs = if ($Quick) { @('--check-audio-safety', 'quick') } else { @('--check-audio-safety') }

    if ($SafetyOnly) {
        Run-Gate 'audio-safety' $renderExe $safetyArgs
    } else {
        Run-Gate 'unit-tests' $testsExe @() -ShowSummaryLine

        $modes = @(
            '--engine', '--multiinstance', '--state', '--seqedit',
            '--meter', '--hihat', '--fx', '--resize', '--morph',
            '--voiceclip', '--midiinput', '--morphdisplay', '--graphs',
            '--check-mcp', '--engines', '--presets', '--presetbrowser',
            '--audit-interaction',
            '--idle processor', '--idle engine-classic', '--idle engine-entropia',
            '--idle processor-fxoff'
        )
        foreach ($mode in $modes) {
            $argsList = $mode -split ' '
            Run-Gate "SCHLAGRender $mode" $renderExe $argsList
        }

        Run-Gate 'audio-safety' $renderExe $safetyArgs -ShowSummaryLine
        Run-Gate 'smoke' $renderExe @('--smoke', (Join-Path $tempRoot 'smoke.wav'), '36')
        Run-Gate 'seq' $renderExe @('--seq', (Join-Path $tempRoot 'seq.wav'), '120')
    }
} finally {
    Remove-Item -Recurse -Force $tempRoot -ErrorAction SilentlyContinue
}

$sw.Stop()
$summary = "run-checks: pass={0} fail={1} elapsed={2:n1}s" -f $pass, $fail, $sw.Elapsed.TotalSeconds
Write-Host $summary

if ($fail -gt 0) {
    Write-Host ('run-checks: FAILED: ' + ($failures -join ', '))
    exit 1
}
Write-Host 'run-checks: OK'
exit 0
