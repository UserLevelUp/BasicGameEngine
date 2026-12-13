# trigger: bge.physics.fuzzball.footfall.measure
$ErrorActionPreference='Stop'
$vs=& "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
& "$vs\Common7\Tools\Launch-VsDevShell.ps1" -Arch amd64 -HostArch amd64 -SkipAutomaticLocation
$base=Join-Path $env:TEMP ("bge-footfall-"+[guid]::NewGuid().ToString("N"))
try {
    & cl.exe /nologo /std:c++20 /EHsc /O2 /DNDEBUG /fp:precise "/I$PSScriptRoot\..\BasicGameEngine\include" "/Fe:$base.exe" "/Fo:$base.obj" "$PSScriptRoot\footfall-check.cpp"
    if ($LASTEXITCODE) {throw "Compile failed"}
    & "$base.exe" "$base.csv"
    if ($LASTEXITCODE) {throw "Footfall validation failed"}
    Copy-Item -LiteralPath "$base.csv" -Destination "$PSScriptRoot\..\docs\bge.physics.fuzzball.footfall.bench.csv"
} finally {
    foreach ($ext in '.obj','.exe','.csv') {
        $file="$base$ext"
        if (Test-Path -LiteralPath $file) {Remove-Item -LiteralPath $file}
    }
}
