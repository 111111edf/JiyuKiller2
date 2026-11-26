@echo off
call "F:\Program\MSVS\2022\Community\VC\Auxiliary\Build\vcvars64.bat" >nul
set MSB="F:\Program\MSVS\2022\Community\MSBuild\Current\Bin\MSBuild.exe"
cd /d F:\proj\JK2\Base
%MSB% base.vcxproj /p:Configuration=Debug /p:Platform=x64 /v:m /nologo
if errorlevel 1 exit /b 1
%MSB% base.vcxproj /p:Configuration=Debug /p:Platform=Win32 /v:m /nologo
if errorlevel 1 exit /b 1
echo BUILD_BASE_DEBUG_OK
