@echo off
cd /d "%~dp0"

set "PATH=C:\msys64\mingw64\bin;%PATH%"
where g++ >nul 2>&1
if errorlevel 1 (
    echo [ERROR] MinGW-w64 g++ not found. Install MSYS2 first:
    echo   winget install MSYS2.MSYS2
    echo   C:\msys64\usr\bin\bash.exe -lc "pacman -S --noconfirm mingw-w64-x86_64-gcc"
    pause
    exit /b 1
)

echo [1/2] Compiling resources...
windres -i src\app.rc -o src\app_res.o --include-dir=src -O coff
if errorlevel 1 (
    echo [ERROR] Resource compile failed
    pause
    exit /b 1
)

echo [2/2] Compiling XiaoUDesk.exe...
g++ -std=c++17 -O2 -municode -mwindows -static ^
    -o XiaoUDesk.exe ^
    src\main.cpp src\desktop.cpp src\config.cpp src\ui.cpp src\settings.cpp src\xui.cpp src\update.cpp src\app_res.o ^
    -lgdiplus -lcomctl32 -lshell32 -lole32 -lcomdlg32 -luuid -lwinhttp
if errorlevel 1 (
    echo [ERROR] Compile failed
    pause
    exit /b 1
)

del /q src\app_res.o 2>nul
echo Done: %~dp0XiaoUDesk.exe
echo To build the installer too, run installer\build_setup.bat
pause
