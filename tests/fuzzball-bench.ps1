# trigger: bge.physics.fuzzball.timing
$ErrorActionPreference='Stop'
$vs = & "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
& "$vs\Common7\Tools\Launch-VsDevShell.ps1" -Arch amd64 -HostArch amd64 -SkipAutomaticLocation
$exe = Join-Path $env:TEMP "bge-fuzz-$PID.exe"
& cl.exe /nologo /std:c++20 /O2 /EHsc /DNDEBUG /fp:precise "/Fe:$exe" "/Fo:$env:TEMP\bge-fuzz-$PID.obj" "$PSScriptRoot\fuzzball-bench.cpp"
if ($LASTEXITCODE) { throw "Compile failed" }
$results = & $exe
if ($LASTEXITCODE) { throw "Benchmark failed" }
$results | Set-Content "$PSScriptRoot\..\docs\bge.physics.fuzzball.csv" -Encoding ascii
