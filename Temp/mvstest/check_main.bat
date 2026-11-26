@echo off
call "F:\Program\MSVS\2022\Community\VC\Auxiliary\Build\vcvars64.bat" >nul
cd /d F:\proj\JK2\Temp\mvstest
if not exist maincheck mkdir maincheck
set INC=/I"F:\proj\JK2\Main\src" /I"F:\proj\JK2\Main\third_party" /I"F:\proj\JK2\Main" /I"F:\proj\JK2" /I"F:\proj\JK2\UILib" /I"F:\proj\JK2\Core\third_party\ffmpeg" /I"F:\proj\JK2\Core\third_party\miniz" /I"F:\proj\JK2\UILib\third_party" /I"F:\proj\JK2\UILib\third_party\cef_wrapper"
cl /nologo /std:c++17 /EHsc /MT /O2 /DNDEBUG /D_CONSOLE /DUNICODE /D_UNICODE /W0 /utf-8 %INC% /c "F:\proj\JK2\Main\src\Script\UserScript.cpp" /Fomaincheck\UserScript.obj
cl /nologo /std:c++17 /EHsc /MT /O2 /DNDEBUG /D_CONSOLE /DUNICODE /D_UNICODE /W0 /utf-8 %INC% /c "F:\proj\JK2\Main\src\Common\CheckUIAccess.cpp" /Fomaincheck\CheckUIAccess.obj
cl /nologo /std:c++17 /EHsc /MT /O2 /DNDEBUG /D_CONSOLE /DUNICODE /D_UNICODE /W0 /utf-8 %INC% /c "F:\proj\JK2\Main\src\Controls\CustomhKeyPanel.cpp" /Fomaincheck\CustomhKeyPanel.obj
cl /nologo /std:c++17 /EHsc /MT /O2 /DNDEBUG /D_CONSOLE /DUNICODE /D_UNICODE /W0 /utf-8 %INC% /c "F:\proj\JK2\Main\src\App\MainWindow.cpp" /Fomaincheck\MainWindow.obj
