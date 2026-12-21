param(
    [Parameter(Mandatory = $true)][string]$RefDir,
    [Parameter(Mandatory = $true)][string]$RefPrefix,
    [Parameter(Mandatory = $true)][string]$TestPrefix
)

# Compares the 30 mockup snapshots (6 voices + 4 pages, Dark + Mid-Dark + Paper)
# pixel by pixel against the reference images in $RefDir.
# Reference file for a snapshot "<RefPrefix>_<name>.png" is
# "$RefDir/<RefPrefix>_<name>.png" (the test prefix is a path prefix,
# usually including the directory and file prefix of the generated PNGs).
# Mid-Dark files end in "_middark.png", Paper in "_paper.png".
# Exit code 0 only if all 30 images match exactly, 1 otherwise.

$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing

$names = @('drum1', 'drum2', 'drum3', 'snare', 'cymbal', 'hihat',
           'fx', 'seq', 'morph', 'settings')

$files = @()
foreach ($name in $names) {
    $files += ($RefPrefix + '_' + $name + '.png')
    $files += ($RefPrefix + '_' + $name + '_middark.png')
    $files += ($RefPrefix + '_' + $name + '_paper.png')
}

function Get-BitmapPixels([System.Drawing.Bitmap]$bmp) {
    $rect = [System.Drawing.Rectangle]::new(0, 0, $bmp.Width, $bmp.Height)
    $data = $bmp.LockBits($rect,
        [System.Drawing.Imaging.ImageLockMode]::ReadOnly,
        [System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
    try {
        $len = [Math]::Abs($data.Stride) * $bmp.Height
        $bytes = [byte[]]::new($len)
        $stride = [Math]::Abs($data.Stride)
        for ($y = 0; $y -lt $bmp.Height; $y++) {
            $src = [IntPtr]::Add($data.Scan0, $y * $data.Stride)
            [System.Runtime.InteropServices.Marshal]::Copy($src, $bytes, $y * $stride, $stride)
        }
        return $bytes
    } finally {
        $bmp.UnlockBits($data)
    }
}

$failed = 0
$missing = 0
$totalDifferent = 0

foreach ($file in $files) {
    $refPath = Join-Path $RefDir $file
    # Strip only the file-name prefix from TestPrefix: TestPrefix is the
    # full path prefix (directory + file prefix); the reference prefix is
    # just the file prefix inside RefDir.
    $testFile = $file
    if ($testFile.StartsWith($RefPrefix)) {
        $testFile = $testFile.Substring($RefPrefix.Length)
    }
    $testPath = $TestPrefix + $testFile

    if (-not (Test-Path -LiteralPath $refPath)) {
        Write-Host ("MISSING REF  {0}" -f $refPath)
        $missing++
        $failed++
        continue
    }
    if (-not (Test-Path -LiteralPath $testPath)) {
        Write-Host ("MISSING TEST {0}" -f $testPath)
        $missing++
        $failed++
        continue
    }

    $refBmp = [System.Drawing.Bitmap]::new($refPath)
    $testBmp = [System.Drawing.Bitmap]::new($testPath)
    try {
        if ($refBmp.Width -ne $testBmp.Width -or $refBmp.Height -ne $testBmp.Height) {
            Write-Host ("DIFF  {0}: size {1}x{2} vs {3}x{4}" -f $file,
                $refBmp.Width, $refBmp.Height, $testBmp.Width, $testBmp.Height)
            $failed++
            continue
        }
        $refBytes = Get-BitmapPixels $refBmp
        $testBytes = Get-BitmapPixels $testBmp
        $diffPixels = 0
        $firstDiff = ''
        $w = $refBmp.Width
        for ($i = 0; $i -lt $refBytes.Length; $i += 4) {
            $dr = [Math]::Abs([int]$refBytes[$i] - [int]$testBytes[$i])
            $dg = [Math]::Abs([int]$refBytes[$i + 1] - [int]$testBytes[$i + 1])
            $db = [Math]::Abs([int]$refBytes[$i + 2] - [int]$testBytes[$i + 2])
            $da = [Math]::Abs([int]$refBytes[$i + 3] - [int]$testBytes[$i + 3])
            if ($dr -ne 0 -or $dg -ne 0 -or $db -ne 0 -or $da -ne 0) {
                $diffPixels++
                if ($firstDiff -eq '') {
                    $p = $i / 4
                    $px = $p % $w
                    $py = [Math]::Floor($p / $w)
                    $firstDiff = (" first at ({0},{1}) ref={2},{3},{4},{5} test={6},{7},{8},{9}" -f
                        $px, $py,
                        $refBytes[$i + 2], $refBytes[$i + 1], $refBytes[$i], $refBytes[$i + 3],
                        $testBytes[$i + 2], $testBytes[$i + 1], $testBytes[$i], $testBytes[$i + 3])
                }
            }
        }
        if ($diffPixels -eq 0) {
            Write-Host ("OK    {0}" -f $file)
        } else {
            Write-Host ("DIFF  {0}: {1} pixel(s) differ;{2}" -f $file, $diffPixels, $firstDiff)
            $totalDifferent += $diffPixels
            $failed++
        }
    } finally {
        $refBmp.Dispose()
        $testBmp.Dispose()
    }
}

Write-Host ("RESULT {0}/{1} images identical, {2} differing image(s), {3} missing" -f
    ($files.Count - $failed), $files.Count, ($failed - $missing), $missing)
if ($failed -ne 0) { exit 1 }
exit 0
