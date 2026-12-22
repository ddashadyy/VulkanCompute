@echo off
setlocal
pushd "%~dp0" || exit /b 1
"vendor\premake\premake5.exe" vs2026
set "result=%errorlevel%"
popd
if /i not "%~1"=="--no-pause" pause
exit /b %result%
