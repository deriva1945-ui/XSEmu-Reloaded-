@echo off
rem XSEmu Reloaded: compila el lanzador en Windows (MSVC 2022 + Qt 6.8.3) y ejecuta sus pruebas.
rem Uso: scripts\build-windows.cmd [Debug|Release] [notests]
rem Variables opcionales: QT_DIR (por defecto C:\Qt\6.8.3\msvc2022_64), VCVARS (ruta a vcvars64.bat).
setlocal
set CONFIG=%1
if "%CONFIG%"=="" set CONFIG=Release
if "%QT_DIR%"=="" set QT_DIR=C:\Qt\6.8.3\msvc2022_64
if "%VCVARS%"=="" set VCVARS=C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat
if not exist "%VCVARS%" set VCVARS=C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat
call "%VCVARS%" >nul || exit /b 1
set ROOT=%~dp0..
set BUILD=%ROOT%\build\%CONFIG%
set TESTS=ON
if /i "%2"=="notests" set TESTS=OFF
cmake -S "%ROOT%\launcher" -B "%BUILD%" -G Ninja -DCMAKE_BUILD_TYPE=%CONFIG% -DCMAKE_PREFIX_PATH="%QT_DIR%" -DXSEMU_LAUNCHER_TESTS=%TESTS% -DXSEMU_FAKE_EMULATOR=%TESTS% -DXSEMU_DEPLOY_QT=OFF || exit /b 1
cmake --build "%BUILD%" || exit /b 1
if /i "%TESTS%"=="OFF" exit /b 0
set PATH=%QT_DIR%\bin;%PATH%
set QT_QPA_PLATFORM=offscreen
ctest --test-dir "%BUILD%" --output-on-failure -j 4
