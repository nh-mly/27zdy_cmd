param([switch]$SkipTests, [switch]$Package, [string]$BuildDirectory = 'build')
$ErrorActionPreference = 'Stop'
$projectRoot = Split-Path -Parent $PSScriptRoot
$buildRoot = [System.IO.Path]::GetFullPath((Join-Path $projectRoot $BuildDirectory))
$cmake = Join-Path $projectRoot '.tools\python\Scripts\cmake.exe'
if (!(Test-Path -LiteralPath $cmake)) { $cmake = (Get-Command cmake -ErrorAction Stop).Source }
$qtRoot = Join-Path $projectRoot '.deps\Qt\6.8.3\msvc2022_64'
$protobufRoot = Join-Path $projectRoot '.deps\protobuf'
$ffmpegRoot = Get-ChildItem -LiteralPath (Join-Path $projectRoot '.deps\ffmpeg') -Directory | Where-Object { Test-Path -LiteralPath (Join-Path $_.FullName 'include\libavcodec\avcodec.h') } | Select-Object -First 1 -ExpandProperty FullName
if (!$ffmpegRoot -or !(Test-Path -LiteralPath (Join-Path $qtRoot 'lib\cmake\Qt6Mqtt\Qt6MqttConfig.cmake'))) { throw 'Local dependencies are missing. See README.md.' }
$env:PATH = (Join-Path $qtRoot 'bin') + ';' + (Join-Path $ffmpegRoot 'bin') + ';' + $env:PATH
Push-Location $projectRoot
try {
    & $cmake --preset windows-local -B $buildRoot "-DFFMPEG_ROOT=$ffmpegRoot" "-DProtobuf_PROTOC_EXECUTABLE=$protobufRoot/bin/protoc.exe" -DProtobuf_USE_STATIC_LIBS=ON
    if ($LASTEXITCODE) { throw 'CMake configure failed' }
    & $cmake --build $buildRoot --config Release -j 4
    if ($LASTEXITCODE) { throw 'Build failed' }
    if (!$SkipTests) {
        $ctest = Join-Path (Split-Path $cmake -Parent) 'ctest.exe'
        & $ctest --test-dir $buildRoot -C Release --output-on-failure
        if ($LASTEXITCODE) {
            foreach ($resultFile in @('core-tests.txt', 'network-tests.txt', 'policy-tests.txt')) {
                $resultPath = Join-Path $buildRoot $resultFile
                if (Test-Path -LiteralPath $resultPath) { Get-Content -LiteralPath $resultPath -Encoding UTF8 }
            }
            throw 'Tests failed'
        }
    }
    if ($Package) { & (Join-Path $PSScriptRoot 'package.ps1') -BuildDirectory $buildRoot }
} finally { Pop-Location }

