# Intel Graphics Optimizer — Backend Nativo em C (Win32 CLI)

Backend leve em C11 + Win32 API (sem dependências externas) para diagnóstico e otimização segura da Intel UHD Graphics, mantendo intactos todos os recursos de segurança do Windows (VBS/HVCI, Defender, Avast) e o perfil de bateria (DC).

## Build

```bat
cd backend
build.bat
```

O executável será gerado em `backend\build\igo_backend.exe`.
Alternativamente, é possível compilar com CMake (`CMakeLists.txt`) usando MinGW-w64 ou MSVC.

## Comandos

| Comando | Descrição |
|---|---|
| `igo_backend.exe status [--json]` | Diagnóstico completo (CPU, GPU, driver, RAM, IGCL, energia AC/DC, registro, cache de shaders e HVCI) |
| `igo_backend.exe apply [--json] [--dry-run] [--games-dir <dir>] [--backup <arq>]` | Cria backup (se ausente) e aplica otimizações seguras AC/registro |
| `igo_backend.exe restore [--json] [--backup <arq>]` | Restaura as configurações a partir do backup `.ini` |
| `igo_backend.exe clear-shaders [--json] [--dry-run]` | Limpa `Intel\ShaderCache` e `D3DSCache` ignorando arquivos em uso |
| `igo_backend.exe deploy-dxvk <pasta_jogo> [--json]` | Grava `dxvk.conf` otimizado para Intel UHD (64 EUs) na pasta do jogo |
| `igo_backend.exe boost-process <pid_ou_exe> [--json]` | Define `HIGH_PRIORITY_CLASS` para priorizar os P-cores |
