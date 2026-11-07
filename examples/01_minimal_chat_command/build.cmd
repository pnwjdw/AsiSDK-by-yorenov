@echo off
setlocal EnableExtensions
set "HERE=%~dp0"
for %%i in ("%HERE%.") do set "NAME=%%~nxi"
set "BUILD=%TEMP%\AsiSDK-examples\%NAME%"
if not "%ASI_BUILD_ROOT%"=="" set "BUILD=%ASI_BUILD_ROOT%\examples\%NAME%"
set "SDK=%HERE%sdk"
if not exist "%SDK%\lib\AsiSDK.lib" set "SDK=%HERE%..\..\sdk"
if not exist "%SDK%\lib\AsiSDK.lib" goto no_sdk
where cl >nul 2>nul
if %errorlevel% equ 0 if defined VSINSTALLDIR goto have_vs
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSWHERE%" goto no_vs
set "VSDIR="
for /f "usebackq delims=" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSDIR=%%i"
if not defined VSDIR goto no_vs
set "PATH=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer;%PATH%"
call "%VSDIR%\Common7\Tools\VsDevCmd.bat" -no_logo -arch=x86 -host_arch=x64 >nul
if %errorlevel% neq 0 goto no_vs
:have_vs
if not defined VSDIR set "VSDIR=%VSINSTALLDIR:~0,-1%"
if not "%VSCMD_ARG_TGT_ARCH%"=="x86" goto wrong_arch
set "CMAKE_EXE=cmake"
if exist "%VSDIR%\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe" set "CMAKE_EXE=%VSDIR%\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
set "NINJA_EXE=%VSDIR%\Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja\ninja.exe"
call :configure
if %errorlevel% equ 0 goto configured
echo [%NAME%] CMake configuration failed; retrying with a clean build directory...
if exist "%BUILD%\CMakeCache.txt" rmdir /s /q "%BUILD%"
call :configure
if %errorlevel% neq 0 goto failed
:configured
"%CMAKE_EXE%" --build "%BUILD%"
if %errorlevel% equ 0 goto built
echo [%NAME%] Build step failed; retrying once...
"%CMAKE_EXE%" --build "%BUILD%"
if %errorlevel% neq 0 goto failed
:built
if not exist "%HERE%bin\*.asi" goto failed
echo [%NAME%] Ready: "%HERE%bin"
exit /b 0

:configure
if not exist "%NINJA_EXE%" goto configure_nmake
"%CMAKE_EXE%" -S "%HERE%." -B "%BUILD%" -G Ninja "-DCMAKE_MAKE_PROGRAM=%NINJA_EXE%" -DCMAKE_BUILD_TYPE=Release
exit /b %errorlevel%
:configure_nmake
"%CMAKE_EXE%" -S "%HERE%." -B "%BUILD%" -G "NMake Makefiles" -DCMAKE_BUILD_TYPE=Release
exit /b %errorlevel%

:no_sdk
echo [%NAME%] AsiSDK was not found: unpack the AsiSDK release into sdk\ next to this example or into sdk\ at the repository root.
exit /b 1
:no_vs
echo [%NAME%] Visual Studio 2022 or newer with the C++ x86 build tools is required.
exit /b 1
:wrong_arch
echo [%NAME%] The x86 MSVC environment is required; run from a plain console or an x86 Developer Command Prompt.
exit /b 1
:failed
echo [%NAME%] Build failed.
exit /b 1
