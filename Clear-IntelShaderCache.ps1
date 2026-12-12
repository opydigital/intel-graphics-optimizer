<#
.SYNOPSIS
    Clears the Intel and Direct3D shader caches on demand.
.DESCRIPTION
    Useful after driver updates or when a game stutters because of a corrupted shader.
    Files currently in use are skipped.
#>
[CmdletBinding()]
param()

$cachePaths = @(
    (Join-Path $env:USERPROFILE 'AppData\LocalLow\Intel\ShaderCache'),
    (Join-Path $env:LOCALAPPDATA 'D3DSCache')
)

$totalFreedBytes = 0L
$removedCount = 0
$skippedCount = 0

foreach ($dir in $cachePaths) {
    if (-not (Test-Path $dir)) {
        Write-Host "Folder not found (skipped): $dir" -ForegroundColor Yellow
        continue
    }

    $files = Get-ChildItem -Path $dir -Recurse -File -ErrorAction SilentlyContinue
    foreach ($f in $files) {
        $len = $f.Length
        try {
            Remove-Item -Path $f.FullName -Force -ErrorAction Stop
            $totalFreedBytes += $len
            $removedCount++
        } catch {
            $skippedCount++
        }
    }
}

$freedMB = [math]::Round($totalFreedBytes / 1MB, 2)
Write-Host "Cleanup complete: $removedCount files removed ($freedMB MB freed). Files in use and skipped: $skippedCount." -ForegroundColor Green
