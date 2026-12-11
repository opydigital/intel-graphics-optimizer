<#
.SYNOPSIS
    Aplica otimizacoes seguras e 100% reversiveis para Intel UHD Graphics (AC / na tomada).
.DESCRIPTION
    Preserva integralmente todos os recursos de seguranca do Windows (VBS, HVCI, Defender, etc.)
    e o perfil de bateria (DC). Cria um backup JSON dos valores originais antes de qualquer alteracao.
#>
[CmdletBinding()]
param()

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

# 1. Verificar privilegios de Administrador
$isAdmin = ([Security.Principal.WindowsPrincipal][Security.Principal.WindowsIdentity]::GetCurrent()).IsInRole(
    [Security.Principal.WindowsBuiltInRole]::Administrator
)
if (-not $isAdmin) {
    throw "Este script precisa ser executado como Administrador."
}

$ScriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$BackupPath = Join-Path $ScriptDir 'backup-original-settings.json'

function Get-PowerCfgAcIndex {
    param(
        [Parameter(Mandatory)][string]$Subgroup,
        [Parameter(Mandatory)][string]$Setting
    )
    $out = & powercfg /qh SCHEME_CURRENT $Subgroup $Setting 2>&1
    if ($LASTEXITCODE -ne 0) {
        throw "Falha ao consultar powercfg ($Subgroup / $Setting): $out"
    }
    $line = $out | Select-String -Pattern '0x[0-9a-fA-F]+' | Select-Object -First 1
    if (-not $line) {
        throw "Nao foi possivel ler o indice AC de powercfg ($Subgroup / $Setting)."
    }
    return [Convert]::ToInt32($line.Matches[0].Value, 16)
}

function Get-RegValueState {
    param(
        [Parameter(Mandatory)][string]$Path,
        [Parameter(Mandatory)][string]$Name
    )
    if (-not (Test-Path $Path)) {
        return @{ KeyExists = $false; ValueExists = $false; Value = $null }
    }
    $item = Get-Item -Path $Path -ErrorAction SilentlyContinue
    if ($null -eq $item) {
        return @{ KeyExists = $false; ValueExists = $false; Value = $null }
    }
    $prop = $item.Property -contains $Name
    if (-not $prop) {
        return @{ KeyExists = $true; ValueExists = $false; Value = $null }
    }
    $val = (Get-ItemProperty -Path $Path -Name $Name).$Name
    return @{ KeyExists = $true; ValueExists = $true; Value = $val }
}

function Get-ExtrasRegSnapshot {
    return [ordered]@{
        EnableTransparency   = Get-RegValueState -Path 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Themes\Personalize' -Name 'EnableTransparency'
        TaskbarAnimations    = Get-RegValueState -Path 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Explorer\Advanced' -Name 'TaskbarAnimations'
        EnableAeroPeek       = Get-RegValueState -Path 'HKCU:\Software\Microsoft\Windows\DWM' -Name 'EnableAeroPeek'
        GlobalUserDisabled   = Get-RegValueState -Path 'HKCU:\Software\Microsoft\Windows\CurrentVersion\BackgroundAccessApplications' -Name 'GlobalUserDisabled'
        SystemResponsiveness = Get-RegValueState -Path 'HKLM:\SOFTWARE\Microsoft\Windows NT\CurrentVersion\Multimedia\SystemProfile' -Name 'SystemResponsiveness'
    }
}

# 2. Backup dos valores originais (somente se ainda nao existir)
if (-not (Test-Path $BackupPath)) {
    Write-Host "Criando backup das configuracoes originais em $BackupPath..." -ForegroundColor Cyan

    $intelGfxSub = '44f3beca-a7c0-460e-9df2-bb8b99e0cba6'
    $intelGfxSet = '3619c3f2-afb2-4afc-b0e9-e7fef372de36'

    $userGpuPath = 'HKCU:\Software\Microsoft\DirectX\UserGpuPreferences'
    $userGpuKeyExists = Test-Path $userGpuPath
    $userGpuProps = @{}
    if ($userGpuKeyExists) {
        $item = Get-Item -Path $userGpuPath
        foreach ($propName in $item.Property) {
            $userGpuProps[$propName] = (Get-ItemProperty -Path $userGpuPath -Name $propName).$propName
        }
    }

    $mmcssGamesPath = 'HKLM:\SOFTWARE\Microsoft\Windows NT\CurrentVersion\Multimedia\SystemProfile\Tasks\Games'

    $backup = [ordered]@{
        CreatedAt = (Get-Date).ToString('o')
        PowerCfg  = @{
            IntelGraphicsPowerPlanAC = Get-PowerCfgAcIndex -Subgroup $intelGfxSub -Setting $intelGfxSet
            PciExpressAspmAC         = Get-PowerCfgAcIndex -Subgroup 'SUB_PCIEXPRESS' -Setting 'ASPM'
        }
        Registry  = [ordered]@{
            UserGpuPreferences = @{
                KeyExists  = $userGpuKeyExists
                Properties = $userGpuProps
            }
            GameDVR_Enabled     = Get-RegValueState -Path 'HKCU:\System\GameConfigStore' -Name 'GameDVR_Enabled'
            AppCaptureEnabled   = Get-RegValueState -Path 'HKCU:\Software\Microsoft\Windows\CurrentVersion\GameDVR' -Name 'AppCaptureEnabled'
            AllowAutoGameMode   = Get-RegValueState -Path 'HKCU:\Software\Microsoft\GameBar' -Name 'AllowAutoGameMode'
            AutoGameModeEnabled = Get-RegValueState -Path 'HKCU:\Software\Microsoft\GameBar' -Name 'AutoGameModeEnabled'
            MmcssGames          = @{
                GpuPriority        = Get-RegValueState -Path $mmcssGamesPath -Name 'GPU Priority'
                Priority           = Get-RegValueState -Path $mmcssGamesPath -Name 'Priority'
                SchedulingCategory = Get-RegValueState -Path $mmcssGamesPath -Name 'Scheduling Category'
                SfioPriority       = Get-RegValueState -Path $mmcssGamesPath -Name 'SFIO Priority'
            }
            Extras              = Get-ExtrasRegSnapshot
        }
    }

    $backup | ConvertTo-Json -Depth 6 | Set-Content -Path $BackupPath -Encoding UTF8
    Write-Host "Backup salvo com sucesso." -ForegroundColor Green
} else {
    $existingBackup = Get-Content -Path $BackupPath -Raw -Encoding UTF8 | ConvertFrom-Json
    if (-not $existingBackup.Registry.PSObject.Properties['Extras']) {
        Write-Host "Atualizando backup existente com snapshot de Registry.Extras..." -ForegroundColor Cyan
        $existingBackup.Registry | Add-Member -NotePropertyName 'Extras' -NotePropertyValue (Get-ExtrasRegSnapshot)
        $existingBackup | ConvertTo-Json -Depth 6 | Set-Content -Path $BackupPath -Encoding UTF8
        Write-Host "Backup atualizado preservando valores originais anteriores." -ForegroundColor Green
    } else {
        Write-Host "Backup original ja existe em $BackupPath (preservado)." -ForegroundColor Yellow
    }
}

# 3. Aplicar Plano de Energia da Intel Graphics (AC -> Maximum Performance = 2)
Write-Host "Configurando Intel(R) Graphics Power Plan (AC) para Maximum Performance..." -ForegroundColor Cyan
& powercfg /setacvalueindex SCHEME_CURRENT 44f3beca-a7c0-460e-9df2-bb8b99e0cba6 3619c3f2-afb2-4afc-b0e9-e7fef372de36 2
if ($LASTEXITCODE -ne 0) { throw "Falha ao definir Intel Graphics Power Plan AC." }

# 4. Desligar PCI Express ASPM (AC -> Desligado = 0)
Write-Host "Configurando PCI Express ASPM (AC) para Desligado..." -ForegroundColor Cyan
& powercfg /setacvalueindex SCHEME_CURRENT SUB_PCIEXPRESS ASPM 0
if ($LASTEXITCODE -ne 0) { throw "Falha ao definir PCI Express ASPM AC." }

& powercfg /setactive SCHEME_CURRENT
if ($LASTEXITCODE -ne 0) { throw "Falha ao reativar o esquema de energia atual." }

# 5. DirectX UserGpuPreferences: SwapEffectUpgradeEnable=1; + GpuPreference=2; para jogos e Lossless Scaling
$userGpuPath = 'HKCU:\Software\Microsoft\DirectX\UserGpuPreferences'
if (-not (Test-Path $userGpuPath)) {
    New-Item -Path $userGpuPath -Force | Out-Null
}

$existingGlobalObj = Get-ItemProperty -Path $userGpuPath -Name 'DirectXUserGlobalSettings' -ErrorAction SilentlyContinue
$existingGlobal = if ($null -ne $existingGlobalObj -and $existingGlobalObj.PSObject.Properties['DirectXUserGlobalSettings']) {
    $existingGlobalObj.DirectXUserGlobalSettings
} else {
    $null
}
if ([string]::IsNullOrWhiteSpace($existingGlobal)) {
    $newGlobal = 'SwapEffectUpgradeEnable=1;'
} elseif ($existingGlobal -notmatch 'SwapEffectUpgradeEnable=') {
    $sep = if ($existingGlobal.EndsWith(';')) { '' } else { ';' }
    $newGlobal = "$existingGlobal${sep}SwapEffectUpgradeEnable=1;"
} else {
    $newGlobal = $existingGlobal -replace 'SwapEffectUpgradeEnable=\d+', 'SwapEffectUpgradeEnable=1'
}
Set-ItemProperty -Path $userGpuPath -Name 'DirectXUserGlobalSettings' -Value $newGlobal -Type String

$gameRoots = @(
    'D:\SteamLibrary\steamapps\common',
    'D:\Games'
)
$ignoreRegex = '^(unins|Crash|UnityCrashHandler|redist|dxsetup|vcredist)'
$registeredExes = @()

foreach ($root in $gameRoots) {
    if (Test-Path $root) {
        $exes = Get-ChildItem -Path $root -Filter '*.exe' -Recurse -File -ErrorAction SilentlyContinue |
            Where-Object { $_.Name -notmatch $ignoreRegex }
        foreach ($exe in $exes) {
            Set-ItemProperty -Path $userGpuPath -Name $exe.FullName -Value 'GpuPreference=2;' -Type String
            $registeredExes += $exe.FullName
        }
    }
}

# 6. Desativar Game DVR em segundo plano
if (-not (Test-Path 'HKCU:\System\GameConfigStore')) {
    New-Item -Path 'HKCU:\System\GameConfigStore' -Force | Out-Null
}
Set-ItemProperty -Path 'HKCU:\System\GameConfigStore' -Name 'GameDVR_Enabled' -Value 0 -Type DWord

$gameDvrPath = 'HKCU:\Software\Microsoft\Windows\CurrentVersion\GameDVR'
if (-not (Test-Path $gameDvrPath)) {
    New-Item -Path $gameDvrPath -Force | Out-Null
}
Set-ItemProperty -Path $gameDvrPath -Name 'AppCaptureEnabled' -Value 0 -Type DWord

# 7. Garantir Modo de Jogo (Game Mode) ativo
$gameBarPath = 'HKCU:\Software\Microsoft\GameBar'
if (-not (Test-Path $gameBarPath)) {
    New-Item -Path $gameBarPath -Force | Out-Null
}
Set-ItemProperty -Path $gameBarPath -Name 'AllowAutoGameMode' -Value 1 -Type DWord
Set-ItemProperty -Path $gameBarPath -Name 'AutoGameModeEnabled' -Value 1 -Type DWord

# 8. Prioridade MMCSS para Jogos (CPU/GPU/I/O)
$mmcssGamesPath = 'HKLM:\SOFTWARE\Microsoft\Windows NT\CurrentVersion\Multimedia\SystemProfile\Tasks\Games'
Set-ItemProperty -Path $mmcssGamesPath -Name 'GPU Priority' -Value 8 -Type DWord
Set-ItemProperty -Path $mmcssGamesPath -Name 'Priority' -Value 6 -Type DWord
Set-ItemProperty -Path $mmcssGamesPath -Name 'Scheduling Category' -Value 'High' -Type String
Set-ItemProperty -Path $mmcssGamesPath -Name 'SFIO Priority' -Value 'High' -Type String

# 9. Extras seguros (DWM/Transparencia, Apps UWP em segundo plano e SystemResponsiveness)
$personalizePath = 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Themes\Personalize'
if (-not (Test-Path $personalizePath)) { New-Item -Path $personalizePath -Force | Out-Null }
Set-ItemProperty -Path $personalizePath -Name 'EnableTransparency' -Value 0 -Type DWord

$advPath = 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Explorer\Advanced'
if (-not (Test-Path $advPath)) { New-Item -Path $advPath -Force | Out-Null }
Set-ItemProperty -Path $advPath -Name 'TaskbarAnimations' -Value 0 -Type DWord

$dwmPath = 'HKCU:\Software\Microsoft\Windows\DWM'
if (-not (Test-Path $dwmPath)) { New-Item -Path $dwmPath -Force | Out-Null }
Set-ItemProperty -Path $dwmPath -Name 'EnableAeroPeek' -Value 0 -Type DWord

$bgAppsPath = 'HKCU:\Software\Microsoft\Windows\CurrentVersion\BackgroundAccessApplications'
if (-not (Test-Path $bgAppsPath)) { New-Item -Path $bgAppsPath -Force | Out-Null }
Set-ItemProperty -Path $bgAppsPath -Name 'GlobalUserDisabled' -Value 1 -Type DWord

$mmcssProfilePath = 'HKLM:\SOFTWARE\Microsoft\Windows NT\CurrentVersion\Multimedia\SystemProfile'
Set-ItemProperty -Path $mmcssProfilePath -Name 'SystemResponsiveness' -Value 10 -Type DWord

Write-Host "`n=== OTIMIZACOES APLICADAS COM SUCESSO ===" -ForegroundColor Green
Write-Host " - Intel(R) Graphics Power Plan (AC): Maximum Performance (2)"
Write-Host " - PCI Express ASPM (AC): Desligado (0)"
Write-Host " - DirectXUserGlobalSettings: $newGlobal"
Write-Host " - Executaveis registrados com Alto Desempenho (GpuPreference=2;): $($registeredExes.Count)"
Write-Host " - Game DVR: Desativado (GameDVR_Enabled=0, AppCaptureEnabled=0)"
Write-Host " - Modo de Jogo (Game Mode): Ativo (1)"
Write-Host " - MMCSS Tasks\Games: GPU Priority=8, Priority=6, Scheduling Category=High, SFIO Priority=High"
Write-Host " - Extras DWM/UI: EnableTransparency=0, TaskbarAnimations=0, EnableAeroPeek=0"
Write-Host " - Apps UWP em segundo plano: Desativados (GlobalUserDisabled=1)"
Write-Host " - MMCSS SystemResponsiveness: 10"
Write-Host " - Recursos de seguranca (VBS/HVCI/Defender/Avast): INTACTOS"
