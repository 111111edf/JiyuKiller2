@echo off
rem 构建 Core 静态库（Release x64 / Win32），供验证 Core/main 改动使用
call "F:\Program\MSVS\2022\Community\VC\Auxiliary\Build\vcvars64.bat" >nul
set MSB="F:\Program\MSVS\2022\Community\MSBuild\Current\Bin\MSBuild.exe"
cd /d F:\proj\JK2\Core
%MSB% Core.vcxproj /p:Configuration=Release /p:Platform=x64 /v:m /nologo
if errorlevel 1 exit /b 1
%MSB% Core.vcxproj /p:Configuration=Release /p:Platform=Win32 /v:m /nologo
if errorlevel 1 exit /b 1
echo BUILD_CORE_OK
