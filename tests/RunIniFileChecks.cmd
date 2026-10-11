@echo off
setlocal
cd /d "%~dp0.."
if not exist "C:\Program Files\Microsoft Visual Studio\18\Community\Common7\Tools\VsDevCmd.bat" exit /b 1
call "C:\Program Files\Microsoft Visual Studio\18\Community\Common7\Tools\VsDevCmd.bat" -arch=x64 -host_arch=x64 >nul
if errorlevel 1 exit /b 1
if not exist build\IniFileChecks mkdir build\IniFileChecks
cl /nologo /std:c++20 /W4 /WX /utf-8 /EHsc /MDd /D_DEBUG /DNOMINMAX /DWIN32_LEAN_AND_MEAN /I src tests\IniFileChecks.cpp src\IniFile.cpp /Fo"build\IniFileChecks\\" /Fe"build\IniFileChecks\IniFileChecks.exe"
if errorlevel 1 exit /b 1
build\IniFileChecks\IniFileChecks.exe
exit /b %errorlevel%
