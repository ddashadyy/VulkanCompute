@echo off
setlocal
set "config=Debug"
if "%~1"=="" goto generate
for %%C in (Debug Release Dist) do if /i "%~1"=="%%C" (
    set "config=%%C"
    goto generate
)
echo Usage: Build.bat [Debug^|Release^|Dist]
exit /b 2

:generate
pushd "%~dp0" || exit /b 1
call :build
set "result=%errorlevel%"
popd
exit /b %result%

:build
call GenerateProject.bat --no-pause
if errorlevel 1 exit /b 1
set "vswhere=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
set "msbuild="
if exist "%vswhere%" (
    for /f "usebackq delims=" %%I in (`"%vswhere%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -find MSBuild\Current\Bin\amd64\MSBuild.exe`) do set "msbuild=%%I"
)
if not defined msbuild for %%I in (MSBuild.exe) do set "msbuild=%%~$PATH:I"
if not defined msbuild (
    echo MSBuild not found. Install Visual Studio 2026 with Desktop development with C++.
    exit /b 1
)
"%msbuild%" VulkanCompute.slnx /nologo /m:1 /nr:false /verbosity:minimal /p:Configuration=%config% /p:Platform=x64
exit /b %errorlevel%
