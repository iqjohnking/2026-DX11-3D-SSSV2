@echo off
setlocal
cd /d "%~dp0.."
if not exist "C:\Program Files\Microsoft Visual Studio\18\Community\Common7\Tools\VsDevCmd.bat" exit /b 1
call "C:\Program Files\Microsoft Visual Studio\18\Community\Common7\Tools\VsDevCmd.bat" -arch=x64 -host_arch=x64 >nul
if errorlevel 1 exit /b 1
if not exist build\InputActionsChecks mkdir build\InputActionsChecks
cl /nologo /std:c++20 /W4 /WX /utf-8 /EHsc /MDd /D_DEBUG /DNOMINMAX /DWIN32_LEAN_AND_MEAN /I src /I third_party\DirectXTK /I packages\Microsoft.GameInput.3.5.283\native\include tests\InputActionsChecks.cpp src\InputActions.cpp src\FreeCameraController.cpp src\Camera.cpp third_party\DirectXTK\SimpleMath.cpp /Fo"build\InputActionsChecks\\" /Fe"build\InputActionsChecks\InputActionsChecks.exe" /link user32.lib d3d11.lib
if errorlevel 1 exit /b 1
build\InputActionsChecks\InputActionsChecks.exe
exit /b %errorlevel%
