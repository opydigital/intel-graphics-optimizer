<#
.SYNOPSIS
    Limpa sob demanda o cache de shaders da Intel e do Direct3D.
.DESCRIPTION
    Util apos atualizacoes de driver ou quando algum jogo apresentar engasgos por shader corrompido.
    Ignora arquivos atualmente em uso sem falhar.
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
        Write-Host "Pasta nao encontrada (ignorada): $dir" -ForegroundColor Yellow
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
Write-Host "Limpeza concluida: $removedCount arquivos removidos ($freedMB MB liberados). Arquivos em uso ignorados: $skippedCount." -ForegroundColor Green
