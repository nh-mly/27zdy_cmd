param([switch]$Local, [switch]$Connect)
$ErrorActionPreference = 'Stop'
$projectRoot = Split-Path -Parent $PSScriptRoot
$qtRoot = Join-Path $projectRoot '.deps\Qt\6.8.3\msvc2022_64'
$ffmpegRoot = Get-ChildItem -LiteralPath (Join-Path $projectRoot '.deps\ffmpeg') -Directory | Select-Object -First 1 -ExpandProperty FullName
$env:PATH = (Join-Path $qtRoot 'bin') + ';' + (Join-Path $ffmpegRoot 'bin') + ';' + $env:PATH
$env:QT_PLUGIN_PATH = Join-Path $qtRoot 'plugins'
$exe = Join-Path $projectRoot 'dist\RMCustomTerminal\RMCustomTerminal.exe'
if (!(Test-Path -LiteralPath $exe)) { $exe = Join-Path $projectRoot 'build\bin\Release\RMCustomTerminal.exe' }
if (!(Test-Path -LiteralPath $exe)) { throw 'Build first: scripts\build.ps1' }
$arguments = @()
if ($Local) { $arguments += '--local' }
if ($Connect) { $arguments += '--connect' }
& $exe @arguments

