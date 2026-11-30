param(
    [Parameter(Mandatory)]
    [ValidateSet('Original', 'Painted')]
    [string]$Mode
)

$ErrorActionPreference = 'Stop'
$projectRoot = Join-Path $PSScriptRoot '../..'
$assetRoots = @('assets', 'bin/x64/Debug/assets', 'bin/x64/Release/assets')
$assetPaths = @(
    'model/DrHeart_Lucian_SF/TEX_Body_ver4.png',
    'model/samgrady_mech_low_poly/mech_d.jpg',
    'model/samgrady_mech_low_poly/converted/enemy_robot_melee_electric.fbx'
)
$changes = @(
    foreach ($assetRoot in $assetRoots) {
        $rootPath = Join-Path $projectRoot $assetRoot
        foreach ($assetPath in $assetPaths) {
            $target = Join-Path $rootPath $assetPath
            if ($assetRoot -ne 'assets' -and -not (Test-Path -LiteralPath $target -PathType Leaf)) {
                continue
            }
            $stem = [IO.Path]::GetFileNameWithoutExtension($target)
            $ext = [IO.Path]::GetExtension($target)
            $original = Join-Path $PSScriptRoot "$stem.original$ext"
            $painted = Join-Path $PSScriptRoot "$stem.painted$ext"
            $desired = Join-Path $PSScriptRoot "$stem.$($Mode.ToLowerInvariant())$ext"
            $currentHash = (Get-FileHash -LiteralPath $target).Hash
            $knownHashes = (Get-FileHash -LiteralPath @($original, $painted)).Hash
            if ($currentHash -notin $knownHashes) {
                throw "Asset has changed since this trial was created: $target"
            }
            if ($currentHash -ne (Get-FileHash -LiteralPath $desired).Hash) {
                [pscustomobject]@{
                    Target = $target
                    Desired = $desired
                    Temporary = "$target.$([guid]::NewGuid()).tmp"
                    Rollback = "$target.$([guid]::NewGuid()).bak"
                }
            }
        }
    }
)

try {
    foreach ($change in $changes) {
        [IO.File]::Copy($change.Desired, $change.Temporary)
    }
    foreach ($change in $changes) {
        [IO.File]::Replace($change.Temporary, $change.Target, $change.Rollback)
    }
}
catch {
    foreach ($change in $changes) {
        if ([IO.File]::Exists($change.Rollback)) {
            [IO.File]::Replace($change.Rollback, $change.Target, $null)
        }
    }
    throw
}
finally {
    foreach ($change in $changes) {
        [IO.File]::Delete($change.Temporary)
    }
}

foreach ($change in $changes) {
    [IO.File]::Delete($change.Rollback)
}
Write-Output "$Mode character assets active ($($changes.Count) files changed)."
