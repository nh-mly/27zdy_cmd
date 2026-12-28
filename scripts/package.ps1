param([string]$BuildDirectory = 'build')
$ErrorActionPreference = 'Stop'
$projectRoot = Split-Path -Parent $PSScriptRoot
$cmake = Join-Path $projectRoot '.tools\python\Scripts\cmake.exe'
if (!(Test-Path -LiteralPath $cmake)) { $cmake = (Get-Command cmake -ErrorAction Stop).Source }
$qtRoot = Join-Path $projectRoot '.deps\Qt\6.8.3\msvc2022_64'
$ffmpegRoot = Get-ChildItem -LiteralPath (Join-Path $projectRoot '.deps\ffmpeg') -Directory | Select-Object -First 1 -ExpandProperty FullName
$destination = Join-Path $projectRoot 'dist\RMCustomTerminal'
$installRoot = if ([System.IO.Path]::IsPathRooted($BuildDirectory)) { $BuildDirectory } else { Join-Path $projectRoot $BuildDirectory }
& $cmake --install $installRoot --config Release --prefix $destination
if ($LASTEXITCODE) { throw 'Install failed' }
& (Join-Path $qtRoot 'bin\windeployqt.exe') --release --no-translations --no-opengl-sw --no-system-d3d-compiler --dir $destination (Join-Path $destination 'RMCustomTerminal.exe')
if ($LASTEXITCODE) { throw 'Qt deployment failed' }
Get-ChildItem -LiteralPath (Join-Path $ffmpegRoot 'bin') -Filter '*.dll' | Copy-Item -Destination $destination
$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
if (Test-Path -LiteralPath $vswhere) {
    $vsInstall = & $vswhere -latest -products '*' -property installationPath
    if ($vsInstall) {
        $crtDirectory = Get-ChildItem -LiteralPath (Join-Path $vsInstall 'VC\Redist\MSVC') -Filter 'Microsoft.VC*.CRT' -Directory -Recurse | Where-Object {
            if ($_.Parent.Name -ne 'x64') { return $false }
            $runtimeFile = Get-Item -LiteralPath (Join-Path $_.FullName 'vcruntime140.dll') -ErrorAction SilentlyContinue
            return $runtimeFile -and $runtimeFile.Length -gt 10000
        } | Sort-Object FullName -Descending | Select-Object -First 1
        if ($crtDirectory) { Get-ChildItem -LiteralPath $crtDirectory.FullName -Filter '*.dll' | Copy-Item -Destination $destination }
    }
}
$licenses = Join-Path $destination 'licenses'
New-Item -ItemType Directory -Force -Path $licenses | Out-Null
Copy-Item -LiteralPath (Join-Path $projectRoot '.deps\qtmqtt-6.8.3\LICENSES') -Destination (Join-Path $licenses 'QtMqtt') -Recurse -Force
Copy-Item -LiteralPath (Join-Path $projectRoot '.deps\protobuf-3.20.3\LICENSE') -Destination (Join-Path $licenses 'Protobuf-LICENSE.txt') -Force
Get-ChildItem -LiteralPath $ffmpegRoot -Filter '*LICENSE*' | Copy-Item -Destination $licenses -Recurse -Force
Copy-Item -LiteralPath (Join-Path $projectRoot 'docs\third-party.md') -Destination $licenses -Force
Write-Output "Application package: $destination"

