# Backend (C / Win32)

Native C11 backend and CLI for Intel Graphics Optimizer. Windows system libraries are used; DXVK installation additionally requires network access and the Windows `tar.exe` utility.

```bat
build.bat        :: builds build\igo_backend.exe (CLI only)
..\build-app.bat :: builds the CLI and the GUI
```

Full command reference: [../docs/CLI.md](../docs/CLI.md). Module overview: [../docs/ARCHITECTURE.md](../docs/ARCHITECTURE.md).

The `install-dxvk <game.exe>` command downloads the latest release from the official [doitsujin/dxvk](https://github.com/doitsujin/dxvk) repository and deploys the architecture-matched DLLs and `dxvk.conf` beside the selected executable. Existing DLLs with the same names are overwritten.
