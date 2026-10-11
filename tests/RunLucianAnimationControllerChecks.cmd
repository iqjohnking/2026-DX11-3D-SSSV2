@echo off
setlocal
cd /d "%~dp0.."
if not exist "C:\Program Files\Microsoft Visual Studio\18\Community\Common7\Tools\VsDevCmd.bat" exit /b 1
call "C:\Program Files\Microsoft Visual Studio\18\Community\Common7\Tools\VsDevCmd.bat" -arch=x64 -host_arch=x64 >nul
if errorlevel 1 exit /b 1
if not exist build\LucianAnimationControllerChecks mkdir build\LucianAnimationControllerChecks
cl /nologo /std:c++20 /W4 /WX /utf-8 /EHsc /MTd /D_DEBUG /DNOMINMAX /DWIN32_LEAN_AND_MEAN /DUNICODE /D_UNICODE /I src /I third_party\DirectXTK /I third_party\assimp\5.2.5\include tests\LucianAnimationControllerChecks.cpp /Fo"build\LucianAnimationControllerChecks\\" /Fe"bin\x64\Debug\LucianAnimationControllerChecks.exe" /link obj\x64\Debug\TextRenderer.obj obj\x64\Debug\Camera.obj obj\x64\Debug\StaticModel.obj obj\x64\Debug\SkinnedModel.obj obj\x64\Debug\MeshRenderer.obj obj\x64\Debug\ModelMaterial.obj obj\x64\Debug\Texture.obj obj\x64\Debug\Shader.obj obj\x64\Debug\SkinningPalette.obj obj\x64\Debug\SimpleMath.obj obj\x64\Debug\DDSTextureLoader11.obj obj\x64\Debug\stb_image.obj obj\x64\Debug\ResourceManager.obj obj\x64\Debug\AssimpPerse.obj obj\x64\Debug\AssimpConverter.obj obj\x64\Debug\AssimpSceneReport.obj obj\x64\Debug\AnimationLoader.obj obj\x64\Debug\Skeleton.obj obj\x64\Debug\AnimationClip.obj obj\x64\Debug\Animator.obj obj\x64\Debug\LucianAnimationController.obj obj\x64\Debug\SoundData.obj /LIBPATH:third_party\assimp\5.2.5\lib assimp-vc143-mtd.lib uuid.lib d3d11.lib d3dcompiler.lib dxgi.lib d2d1.lib dwrite.lib ole32.lib user32.lib
if errorlevel 1 exit /b 1
copy /y third_party\assimp\5.2.5\bin\assimp-vc143-mtd.dll bin\x64\Debug\ >nul
if errorlevel 1 exit /b 1
bin\x64\Debug\LucianAnimationControllerChecks.exe
exit /b %errorlevel%
