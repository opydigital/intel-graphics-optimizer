<#
.SYNOPSIS
    Restaura exatamente as configuracoes originais salvas em backup-original-settings.json.
#>
[CmdletBinding()]
param()

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

$isAdmin = ([Security.Principal.WindowsPrincipal][Security.Principal.WindowsIdentity]::GetCurrent()).IsInRole(
    [Security.Principal.WindowsBuiltInRole]::Administrator
)
if (-not $isAdmin) {
    throw "Este script precisa ser executado como Administrador."
}

$ScriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$BackupPath = Join-Path $ScriptDir 'backup-original-settings.json'

if (-not (Test-Path $BackupPath)) {
    throw "Arquivo de backup nao encontrado: $BackupPath"
}

$backup = Get-Content -Path $BackupPath -Raw -Encoding UTF8 | ConvertFrom-Json

function Restore-RegValueState {
    param(
        [Parameter(Mandatory)][string]$Path,
        [Parameter(Mandatory)][string]$Name,
        [Parameter(Mandatory)]$State,
        [Parameter(Mandatory)][string]$Type
    )
    if (-not $State.KeyExists) {
        if (Test-Path $Path) {
            Remove-Item -Path $Path -Recurse -Force -ErrorAction SilentlyContinue
        }
        return
    }
    if (-not $State.ValueExists) {
        if (Test-Path $Path) {
            Remove-ItemProperty -Path $Path -Name $Name -ErrorAction SilentlyContinue
        }
        return
    }
    Set-ItemProperty -Path $Path -Name $Name -Value $State.Value -Type $Type
}

Write-Host "Restaurando politicas de energia AC..." -ForegroundColor Cyan
& powercfg /setacvalueindex SCHEME_CURRENT 44f3beca-a7c0-460e-9df2-bb8b99e0cba6 3619c3f2-afb2-4afc-b0e9-e7fef372de36 ([int]$backup.PowerCfg.IntelGraphicsPowerPlanAC)
& powercfg /setacvalueindex SCHEME_CURRENT SUB_PCIEXPRESS ASPM ([int]$backup.PowerCfg.PciExpressAspmAC)
& powercfg /setactive SCHEME_CURRENT

Write-Host "Restaurando UserGpuPreferences..." -ForegroundColor Cyan
$userGpuPath = 'HKCU:\Software\Microsoft\DirectX\UserGpuPreferences'
$gpuBackup = $backup.Registry.UserGpuPreferences
if (-not $gpuBackup.KeyExists) {
    if (Test-Path $userGpuPath) {
        Remove-Item -Path $userGpuPath -Recurse -Force
    }
} else {
    if (Test-Path $userGpuPath) {
        $item = Get-Item -Path $userGpuPath
        foreach ($propName in $item.Property) {
            Remove-ItemProperty -Path $userGpuPath -Name $propName -ErrorAction SilentlyContinue
        }
    } else {
        New-Item -Path $userGpuPath -Force | Out-Null
    }
    if ($gpuBackup.Properties) {
        foreach ($p in $gpuBackup.Properties.PSObject.Properties) {
            Set-ItemProperty -Path $userGpuPath -Name $p.Name -Value $p.Value -Type String
        }
    }
}

Write-Host "Restaurando GameDVR, GameBar e MMCSS..." -ForegroundColor Cyan
Restore-RegValueState -Path 'HKCU:\System\GameConfigStore' -Name 'GameDVR_Enabled' -State $backup.Registry.GameDVR_Enabled -Type 'DWord'
Restore-RegValueState -Path 'HKCU:\Software\Microsoft\Windows\CurrentVersion\GameDVR' -Name 'AppCaptureEnabled' -State $backup.Registry.AppCaptureEnabled -Type 'DWord'
Restore-RegValueState -Path 'HKCU:\Software\Microsoft\GameBar' -Name 'AllowAutoGameMode' -State $backup.Registry.AllowAutoGameMode -Type 'DWord'
Restore-RegValueState -Path 'HKCU:\Software\Microsoft\GameBar' -Name 'AutoGameModeEnabled' -State $backup.Registry.AutoGameModeEnabled -Type 'DWord'

$mmcssGamesPath = 'HKLM:\SOFTWARE\Microsoft\Windows NT\CurrentVersion\Multimedia\SystemProfile\Tasks\Games'
Restore-RegValueState -Path $mmcssGamesPath -Name 'GPU Priority' -State $backup.Registry.MmcssGames.GpuPriority -Type 'DWord'
Restore-RegValueState -Path $mmcssGamesPath -Name 'Priority' -State $backup.Registry.MmcssGames.Priority -Type 'DWord'
Restore-RegValueState -Path $mmcssGamesPath -Name 'Scheduling Category' -State $backup.Registry.MmcssGames.SchedulingCategory -Type 'String'
Restore-RegValueState -Path $mmcssGamesPath -Name 'SFIO Priority' -State $backup.Registry.MmcssGames.SfioPriority -Type 'String'

if ($backup.Registry.PSObject.Properties['Extras']) {
    Write-Host "Restaurando extras seguros (DWM/Transparencia, UWP Background e SystemResponsiveness)..." -ForegroundColor Cyan
    $extras = $backup.Registry.Extras
    Restore-RegValueState -Path 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Themes\Personalize' -Name 'EnableTransparency' -State $extras.EnableTransparency -Type 'DWord'
    Restore-RegValueState -Path 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Explorer\Advanced' -Name 'TaskbarAnimations' -State $extras.TaskbarAnimations -Type 'DWord'
    Restore-RegValueState -Path 'HKCU:\Software\Microsoft\Windows\DWM' -Name 'EnableAeroPeek' -State $extras.EnableAeroPeek -Type 'DWord'
    Restore-RegValueState -Path 'HKCU:\Software\Microsoft\Windows\CurrentVersion\BackgroundAccessApplications' -Name 'GlobalUserDisabled' -State $extras.GlobalUserDisabled -Type 'DWord'
    Restore-RegValueState -Path 'HKLM:\SOFTWARE\Microsoft\Windows NT\CurrentVersion\Multimedia\SystemProfile' -Name 'SystemResponsiveness' -State $extras.SystemResponsiveness -Type 'DWord'
}

Write-Host "Configuracoes originais restauradas com sucesso." -ForegroundColor Green
