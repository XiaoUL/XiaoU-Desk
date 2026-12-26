@echo off
cd /d "%~dp0"
set "PATH=C:\msys64\mingw64\bin;%PATH%"
cd /d "%~dp0.."

where windres >nul 2>&1
if errorlevel 1 (
    echo [ERROR] windres not found. Install MSYS2 MinGW-w64 first.
    pause
    exit /b 1
)

echo [1/3] Compiling app resources...
windres -i src\app.rc -o src\app_res.o --include-dir=src -O coff
if errorlevel 1 ( echo [ERROR] app.rc failed & pause & exit /b 1 )

echo [2/3] Compiling XiaoUDesk.exe...
g++ -std=c++17 -O2 -municode -mwindows -static -o XiaoUDesk.exe ^
    src\main.cpp src\desktop.cpp src\config.cpp src\ui.cpp src\settings.cpp src\xui.cpp src\app_res.o ^
    -lgdiplus -lcomctl32 -lshell32 -lole32 -lcomdlg32 -luuid -lwinhttp
if errorlevel 1 ( echo [ERROR] app compile failed & pause & exit /b 1 )

echo [3/3] Compiling setup resources and installer...
windres -i installer\setup.rc -o installer\setup_res.o --include-dir=installer --include-dir=src -O coff
if errorlevel 1 ( echo [ERROR] setup.rc failed & pause & exit /b 1 )
g++ -std=c++17 -O2 -municode -mwindows -static -o XiaoUDesk-Setup.exe ^
    installer\setup.cpp src\xui.cpp installer\setup_res.o ^
    -lgdiplus -lcomctl32 -lshell32 -lole32 -luuid -lshlwapi -lversion
if errorlevel 1 ( echo [ERROR] setup compile failed & pause & exit /b 1 )

echo.
echo === Done ===
echo   XiaoUDesk.exe          (portable app)
echo   XiaoUDesk-Setup.exe    (installer)
del /q src\app_res.o installer\setup_res.o 2>nul
pause
