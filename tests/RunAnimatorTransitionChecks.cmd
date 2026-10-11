@echo off
setlocal
cd /d "%~dp0.."
if not exist "C:\Program Files\Microsoft Visual Studio\18\Community\Common7\Tools\VsDevCmd.bat" exit /b 1
call "C:\Program Files\Microsoft Visual Studio\18\Community\Common7\Tools\VsDevCmd.bat" -arch=x64 -host_arch=x64 >nul
if errorlevel 1 exit /b 1
if not exist build\AnimatorTransitionChecks mkdir build\AnimatorTransitionChecks
cl /nologo /std:c++20 /W4 /WX /utf-8 /EHsc /MDd /D_DEBUG /DNOMINMAX /DWIN32_LEAN_AND_MEAN /I src /I third_party\DirectXTK tests\AnimatorTransitionChecks.cpp src\AnimationClip.cpp src\Animator.cpp third_party\DirectXTK\SimpleMath.cpp /Fo"build\AnimatorTransitionChecks\\" /Fe"build\AnimatorTransitionChecks\AnimatorTransitionChecks.exe" /link user32.lib d3d11.lib
if errorlevel 1 exit /b 1
build\AnimatorTransitionChecks\AnimatorTransitionChecks.exe
exit /b %errorlevel%
