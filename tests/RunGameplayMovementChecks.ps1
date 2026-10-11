$ErrorActionPreference = 'Stop'
Set-Location (Join-Path $PSScriptRoot '..')
if (!(Test-Path 'obj/x64/Debug/GameScene.obj')) { throw 'Build Debug/x64 first.' }
New-Item -ItemType Directory -Force 'build/GameplayMovementChecks' | Out-Null
[xml]$project = Get-Content -LiteralPath '2026-DX11-3D-SSSV2.vcxproj' -Raw
$excluded = @('main', 'Application', 'Game', 'DebugManager', 'Renderer', 'InputManager', 'GameObjectCollection')
$objects = @($project.Project.ItemGroup.ClCompile | ForEach-Object {
    if ($_.Include) {
        $stem = [IO.Path]::GetFileNameWithoutExtension($_.Include)
        if ($stem -notin $excluded) { Join-Path 'obj/x64/Debug' ($stem + '.obj') }
    }
})
$arguments = @('/nologo','/std:c++20','/W4','/WX','/utf-8','/EHsc','/MTd','/D_DEBUG','/DNOMINMAX','/DWIN32_LEAN_AND_MEAN','/DUNICODE','/D_UNICODE',
    '/I','src','/I','third_party/DirectXTK','/I','third_party/assimp/5.2.5/include','/I','packages/Microsoft.GameInput.3.5.283/native/include',
    'tests/GameplayMovementChecks.cpp','/Fobuild/GameplayMovementChecks/GameplayMovementChecks.obj','/Febin/x64/Debug/GameplayMovementChecks.exe','/link')
$arguments += $objects
$arguments += @('/LIBPATH:third_party/assimp/5.2.5/lib','assimp-vc143-mtd.lib','uuid.lib','d3d11.lib','d3dcompiler.lib','dxgi.lib','d2d1.lib','dwrite.lib','ole32.lib','user32.lib','xaudio2.lib','imm32.lib','dwmapi.lib')
& cl.exe @arguments
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& 'bin/x64/Debug/GameplayMovementChecks.exe'
exit $LASTEXITCODE
