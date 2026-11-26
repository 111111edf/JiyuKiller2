@echo off
call "F:\Program\MSVS\2022\Community\VC\Auxiliary\Build\vcvars64.bat" >nul
cd /d F:\proj\JK2\Temp\mvstest
cl /nologo /std:c++17 /EHsc /MT /O2 /DNDEBUG /W3 /utf-8 ^
 /I"F:\proj\JK2" /I"F:\proj\JK2\Core" /I"F:\proj\JK2\Core\third_party\ffmpeg" /I"F:\proj\JK2\Core\third_party\miniz" ^
 test.cpp /Fe:test.exe ^
 /link /LTCG /LIBPATH:"F:\proj\JK2\Core\Lib\x64" /LIBPATH:"F:\proj\JK2\Base\Lib\x64" /LIBPATH:"F:\proj\JK2\Lib\x64" ^
 Core.lib base.lib libInjecter.lib avformat.lib avcodec.lib avutil.lib swscale.lib swresample.lib zlib.lib ^
 ole32.lib oleaut32.lib shell32.lib shlwapi.lib advapi32.lib psapi.lib dbghelp.lib ws2_32.lib gdiplus.lib user32.lib gdi32.lib winmm.lib version.lib ntdll.lib dwmapi.lib
