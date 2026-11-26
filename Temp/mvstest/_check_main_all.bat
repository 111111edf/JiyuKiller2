@echo off
rem Header-consistency check: compile every Main translation unit (compile only, no link).
rem Usage: _check_main_all.bat <out-dir-name>
setlocal
set OUTDIR=%~1
if "%OUTDIR%"=="" set OUTDIR=checkall
call "F:\Program\MSVS\2022\Community\VC\Auxiliary\Build\vcvars64.bat" >nul
cd /d F:\proj\JK2\Temp\mvstest
if not exist "%OUTDIR%" mkdir "%OUTDIR%"
set INC=/I"F:\proj\JK2\Main\src" /I"F:\proj\JK2\Main\third_party" /I"F:\proj\JK2\Main" /I"F:\proj\JK2" /I"F:\proj\JK2\UILib" /I"F:\proj\JK2\Core\third_party\ffmpeg" /I"F:\proj\JK2\Core\third_party\miniz" /I"F:\proj\JK2\UILib\third_party" /I"F:\proj\JK2\UILib\third_party\cef_wrapper"
for /r "F:\proj\JK2\Main\src" %%F in (*.cpp) do (
  cl /nologo /std:c++17 /EHsc /MT /O2 /DNDEBUG /D_CONSOLE /DUNICODE /D_UNICODE /W0 /utf-8 %INC% /c "%%F" /Fo"%OUTDIR%\%%~nF.obj" >"%OUTDIR%\%%~nF.log" 2>&1
  if errorlevel 1 (
    echo FAIL %%~nF
  ) else (
    echo OK   %%~nF
  )
)
echo CHECK_DONE
