@echo off
setlocal enabledelayedexpansion

set "ROOT_DIR=%~dp0"
set "BUILD_DIR=%ROOT_DIR%backend\build"
if not exist "%BUILD_DIR%" mkdir "%BUILD_DIR%"

set "GCC_EXE="
set "WINDRES_EXE="

if exist "C:\w64devkit\bin\gcc.exe" (
    set "GCC_EXE=C:\w64devkit\bin\gcc.exe"
    set "WINDRES_EXE=C:\w64devkit\bin\windres.exe"
    set "PATH=C:\w64devkit\bin;%PATH%"
    goto :found_tools
)

where gcc >nul 2>nul
if %errorlevel%==0 (
    for /f "delims=" %%I in ('where gcc') do (
        set "GCC_EXE=%%I"
        set "WINDRES_EXE=%%~dpIwindres.exe"
        goto :found_tools
    )
)

for /d %%D in ("%LOCALAPPDATA%\Microsoft\WinGet\Packages\BrechtSanders.WinLibs*" "C:\mingw*" "C:\msys64\mingw64" "C:\msys64\ucrt64") do (
    if exist "%%D\bin\gcc.exe" (
        set "GCC_EXE=%%D\bin\gcc.exe"
        set "WINDRES_EXE=%%D\bin\windres.exe"
        set "PATH=%%D\bin;%PATH%"
        goto :found_tools
    )
)

echo [ERROR] gcc.exe/windres.exe were not found.
exit /b 1

:found_tools
echo Usando compilador: "%GCC_EXE%"

echo [1/3] Compilando CLI backend\build\igo_backend.exe...
"%GCC_EXE%" -std=c11 -O2 -Wall -Wextra -DUNICODE -D_UNICODE -DWIN32_LEAN_AND_MEAN -D_WIN32_WINNT=0x0A00 ^
    -I"%ROOT_DIR%backend\include" ^
    "%ROOT_DIR%backend\src\main.c" ^
    "%ROOT_DIR%backend\src\igo_sysinfo.c" ^
    "%ROOT_DIR%backend\src\igo_igcl.c" ^
    "%ROOT_DIR%backend\src\igo_power.c" ^
    "%ROOT_DIR%backend\src\igo_registry.c" ^
    "%ROOT_DIR%backend\src\igo_backup.c" ^
    "%ROOT_DIR%backend\src\igo_shader.c" ^
    "%ROOT_DIR%backend\src\igo_process.c" ^
    -o "%BUILD_DIR%\igo_backend.exe" ^
    -ladvapi32 -lpowrprof -lshell32 -lole32 -lwinhttp
if %errorlevel% neq 0 exit /b %errorlevel%

echo [2/3] Compilando recursos GUI (app.rc)...
"%WINDRES_EXE%" "%ROOT_DIR%gui\app.rc" -O coff -o "%BUILD_DIR%\app.res"
if %errorlevel% neq 0 exit /b %errorlevel%

echo [3/3] Compilando aplicativo GUI IntelGraphicsOptimizer.exe...
"%GCC_EXE%" -std=c11 -O2 -Wall -Wextra -DUNICODE -D_UNICODE -DWIN32_LEAN_AND_MEAN -D_WIN32_WINNT=0x0A00 -mwindows ^
    -I"%ROOT_DIR%backend\include" ^
    "%ROOT_DIR%gui\src\gui_main.c" ^
    "%ROOT_DIR%backend\src\igo_sysinfo.c" ^
    "%ROOT_DIR%backend\src\igo_igcl.c" ^
    "%ROOT_DIR%backend\src\igo_power.c" ^
    "%ROOT_DIR%backend\src\igo_registry.c" ^
    "%ROOT_DIR%backend\src\igo_backup.c" ^
    "%ROOT_DIR%backend\src\igo_shader.c" ^
    "%ROOT_DIR%backend\src\igo_process.c" ^
    "%BUILD_DIR%\app.res" ^
    -o "%ROOT_DIR%IntelGraphicsOptimizer.exe" ^
    -ladvapi32 -lpowrprof -lshell32 -lole32 -lwinhttp -lcomdlg32 -lcomctl32 -lgdi32 -luser32
if %errorlevel% neq 0 exit /b %errorlevel%

echo [OK] Executable created: "%ROOT_DIR%IntelGraphicsOptimizer.exe"
exit /b 0
