@echo off
setlocal enabledelayedexpansion

set "SCRIPT_DIR=%~dp0"
set "BUILD_DIR=%SCRIPT_DIR%build"
if not exist "%BUILD_DIR%" mkdir "%BUILD_DIR%"

set "GCC_EXE="
where gcc >nul 2>nul
if %errorlevel%==0 (
    for /f "delims=" %%I in ('where gcc') do (
        set "GCC_EXE=%%I"
        goto :found_gcc
    )
)

for /d %%D in ("%LOCALAPPDATA%\Microsoft\WinGet\Packages\BrechtSanders.WinLibs*") do (
    if exist "%%D\mingw64\bin\gcc.exe" (
        set "GCC_EXE=%%D\mingw64\bin\gcc.exe"
        set "PATH=%%D\mingw64\bin;%PATH%"
        goto :found_gcc
    )
)

if exist "C:\w64devkit\bin\gcc.exe" (
    set "GCC_EXE=C:\w64devkit\bin\gcc.exe"
    set "PATH=C:\w64devkit\bin;%PATH%"
    goto :found_gcc
)

if exist "C:\ProgramData\mingw64\mingw64\bin\gcc.exe" (
    set "GCC_EXE=C:\ProgramData\mingw64\mingw64\bin\gcc.exe"
    set "PATH=C:\ProgramData\mingw64\mingw64\bin;%PATH%"
    goto :found_gcc
)

for /d %%D in ("C:\mingw*" "C:\msys64\mingw64" "C:\msys64\ucrt64") do (
    if exist "%%D\bin\gcc.exe" (
        set "GCC_EXE=%%D\bin\gcc.exe"
        set "PATH=%%D\bin;%PATH%"
        goto :found_gcc
    )
)

echo [ERROR] gcc.exe was not found on PATH or in the standard WinLibs/MinGW folders.
exit /b 1

:found_gcc
echo Usando compilador: "%GCC_EXE%"
"%GCC_EXE%" -std=c11 -O2 -Wall -Wextra -DUNICODE -D_UNICODE -DWIN32_LEAN_AND_MEAN -D_WIN32_WINNT=0x0A00 ^
    -I"%SCRIPT_DIR%include" ^
    "%SCRIPT_DIR%src\main.c" ^
    "%SCRIPT_DIR%src\igo_sysinfo.c" ^
    "%SCRIPT_DIR%src\igo_igcl.c" ^
    "%SCRIPT_DIR%src\igo_power.c" ^
    "%SCRIPT_DIR%src\igo_registry.c" ^
    "%SCRIPT_DIR%src\igo_backup.c" ^
    "%SCRIPT_DIR%src\igo_shader.c" ^
    "%SCRIPT_DIR%src\igo_process.c" ^
    -o "%BUILD_DIR%\igo_backend.exe" ^
    -ladvapi32 -lpowrprof -lshell32 -lole32 -lwinhttp

if %errorlevel% neq 0 (
    echo [ERROR] Build failed.
    exit /b %errorlevel%
)

echo [OK] Binary created at: "%BUILD_DIR%\igo_backend.exe"
exit /b 0
