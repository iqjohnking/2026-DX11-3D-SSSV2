@echo off
setlocal
cd /d "%~dp0.."
if not exist "C:\Program Files\Microsoft Visual Studio\18\Community\Common7\Tools\VsDevCmd.bat" exit /b 1
call "C:\Program Files\Microsoft Visual Studio\18\Community\Common7\Tools\VsDevCmd.bat" -arch=x64 -host_arch=x64 >nul
if errorlevel 1 exit /b 1
if not exist build\MovementCameraChecks mkdir build\MovementCameraChecks
cl /nologo /std:c++20 /W4 /WX /utf-8 /EHsc /MDd /D_DEBUG /DNOMINMAX /DWIN32_LEAN_AND_MEAN /I src /I third_party\DirectXTK /I packages\Microsoft.GameInput.3.5.283\native\include tests\MovementCameraChecks.cpp src\InputActions.cpp src\Camera.cpp src\GameplayCameraController.cpp src\PlayableCharacterBase.cpp src\CharacterBase.cpp src\CharacterMovementComponent.cpp src\EnvironmentSurfaceQuery.cpp src\CollisionSystem.cpp src\CollisionGeometry.cpp src\Collider.cpp third_party\DirectXTK\SimpleMath.cpp /Fo"build\MovementCameraChecks\\" /Fe"build\MovementCameraChecks\MovementCameraChecks.exe" /link user32.lib d3d11.lib
if errorlevel 1 exit /b 1
build\MovementCameraChecks\MovementCameraChecks.exe
exit /b %errorlevel%
