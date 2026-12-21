@echo off
setlocal

set "JK2=%~dp0.."
set "BASE=%JK2%\Base"
set "OPENSSL=%BASE%\third_party\openssl\dist\x64\release_mt"

call "F:\Program\MSVS\2022\Community\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 (
    echo vcvars64.bat failed
    exit /b 1
)

pushd "%~dp0"
cl /nologo /utf-8 /std:c++17 /EHsc /MT /O2 /DNOMINMAX /DWIN32 /D_WINDOWS ^
    /I "%JK2%" /I "%BASE%" ^
    http_example.cpp /Fe:http_example.exe ^
    /link /LIBPATH:"%BASE%\Lib\x64" /LIBPATH:"%OPENSSL%\lib" ^
    base.lib libssl.lib libcrypto.lib ^
    ws2_32.lib iphlpapi.lib snmpapi.lib Netapi32.lib ^
    crypt32.lib advapi32.lib user32.lib gdi32.lib bcrypt.lib
if errorlevel 1 (
    popd
    exit /b 1
)

http_example.exe
set "RESULT=%ERRORLEVEL%"
popd
exit /b %RESULT%
