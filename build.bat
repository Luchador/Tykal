@echo off
setlocal
pushd "%~dp0" || exit /b 1

rem Prefer a standalone CMake, then the copy bundled with Visual Studio.
set "CMAKE=cmake"
where cmake >nul 2>&1
if not errorlevel 1 goto configure
set "FINDER=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%FINDER%" goto missing
for /f "usebackq delims=" %%i in (`"%FINDER%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSROOT=%%i"
set "CMAKE=%VSROOT%\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
if not exist "%CMAKE%" goto missing

:configure
"%CMAKE%" -S . -B build -A x64 || goto failed
"%CMAKE%" --build build --config Release --parallel || goto failed
echo.
echo Tykal and Tykal Editor are ready in "%CD%\build\bin\Release".
popd
exit /b 0

:missing
echo Install CMake and the Visual Studio Desktop development with C++ workload.
:failed
popd
pause
exit /b 1
