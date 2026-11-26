@echo off
setlocal
set ARCH=%1
if "%ARCH%"=="" set ARCH=x64
set CONFIG=%2
if "%CONFIG%"=="" set CONFIG=Debug

if /I "%ARCH%"=="x64" (
  set VCVARGS=-arch=x64
  set PLAT=x64
) else (
  set VCVARGS=-arch=x86
  set PLAT=Win32
)

if /I "%CONFIG%"=="Debug" (
  set LIBDIR=F:\proj\JK2\Lib\%PLAT%_d
  set LIBNAME=base_d.lib
  set OPENSSL=F:\proj\JK2\Base\third_party\openssl\dist\%PLAT%\debug
  set RUNTIME=/MTd
  set DEFS=/D_DEBUG
) else (
  set LIBDIR=F:\proj\JK2\Lib\%PLAT%
  set LIBNAME=base.lib
  set OPENSSL=F:\proj\JK2\Base\third_party\openssl\dist\%PLAT%\release
  set RUNTIME=/MT
  set DEFS=/DNDEBUG
)

call "F:\Program\MSVS\2022\Community\Common7\Tools\VsDevCmd.bat" %VCVARGS% >nul
cd /d "%~dp0"
cl /nologo /utf-8 /std:c++17 /EHsc %RUNTIME% /DWIN32 /D_WINDOWS /DUNICODE /D_UNICODE /DNOMINMAX %DEFS% ^
  /I F:\proj\JK2 /I "%OPENSSL%\include" ^
  test_file_handle.cpp ^
  /Fe:test_file_handle_%ARCH%_%CONFIG%.exe ^
  /link /LIBPATH:"%LIBDIR%" /LIBPATH:"%OPENSSL%\lib" ^
  %LIBNAME% libssl.lib libcrypto.lib ws2_32.lib crypt32.lib advapi32.lib ^
  user32.lib gdi32.lib bcrypt.lib iphlpapi.lib snmpapi.lib Netapi32.lib ^
  ntdll.lib Shell32.lib Comdlg32.lib Psapi.lib Ole32.lib OleAut32.lib
if errorlevel 1 exit /b 1
echo built test_file_handle_%ARCH%_%CONFIG%.exe
