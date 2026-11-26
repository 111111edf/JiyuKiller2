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
  set MEDIA=Media.lib
  set RUNTIME=/MTd
  set DEFS=/D_DEBUG
) else (
  set LIBDIR=F:\proj\JK2\Lib\%PLAT%
  set MEDIA=Media.lib
  set RUNTIME=/MT
  set DEFS=/DNDEBUG
)

call "F:\Program\MSVS\2022\Community\Common7\Tools\VsDevCmd.bat" %VCVARGS% >nul
cd /d "%~dp0"
cl /nologo /utf-8 /std:c++17 /EHsc %RUNTIME% /DWIN32 /D_WINDOWS /DUNICODE /D_UNICODE /DNOMINMAX %DEFS% ^
  /I F:\proj\JK2 ^
  test_video.cpp ^
  /Fe:test_video_%ARCH%_%CONFIG%.exe ^
  /link /LIBPATH:"%LIBDIR%" ^
  %MEDIA% avcodec.lib avformat.lib avutil.lib swscale.lib swresample.lib ^
  dsound.lib ole32.lib ws2_32.lib crypt32.lib advapi32.lib user32.lib ^
  gdi32.lib shell32.lib bcrypt.lib
if errorlevel 1 exit /b 1
echo built test_video_%ARCH%_%CONFIG%.exe
