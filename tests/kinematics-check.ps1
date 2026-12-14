# trigger: bge.studio.kinematics.rig
$ErrorActionPreference='Stop'
$vs=& "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
& "$vs\Common7\Tools\Launch-VsDevShell.ps1" -Arch amd64 -HostArch amd64 -SkipAutomaticLocation
$base=Join-Path $env:TEMP ("bge-kinematics-"+[guid]::NewGuid().ToString("N"))
try {
    & cl.exe /nologo /std:c++20 /EHsc /O2 /fp:precise "/I$PSScriptRoot\..\BasicGameEngine\include" "/Fe:$base.exe" "/Fo:$base.obj" "$PSScriptRoot\kinematics-check.cpp"
    if ($LASTEXITCODE) {throw "Compile failed"}
    & "$base.exe"
    if ($LASTEXITCODE) {throw "Kinematics validation failed"}
} finally {
    foreach ($ext in '.obj','.exe') {
        $file="$base$ext"
        if (Test-Path -LiteralPath $file) {Remove-Item -LiteralPath $file}
    }
}
