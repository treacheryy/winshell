# Builds winshell and puts it into dist with everything it needs.
param([string]$Qt, [switch]$Test)
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
Set-Location (Split-Path $PSScriptRoot)

if (-not $Qt) {
    $Qt = Get-ChildItem C:\Qt\6.*\msvc*_64 -Directory -ErrorAction Ignore | Sort-Object { [version]$_.Parent.Name } | Select-Object -Last 1
    if (-not $Qt) { throw 'No Qt in C:\Qt. Say where it is: -Qt D:\Qt\6.11.3\msvc2022_64' }
}
foreach ($part in 'qml\Qt5Compat\GraphicalEffects', 'bin\Qt6ShaderTools.dll') {
    if (-not (Test-Path "$Qt\$part")) { throw "$Qt has no $part. The Qt installer has it under Additional Libraries: Qt 5 Compatibility Module, Qt Shader Tools" }
}
$studio = & "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $studio) { throw 'Visual Studio with C++ is not installed' }
if (-not $env:VSCMD_VER) {
    cmd /c "`"$studio\VC\Auxiliary\Build\vcvars64.bat`" >nul && set" | ForEach-Object { $name, $value = $_ -split '=', 2; Set-Item "env:$name" $value }
}
$env:PATH = "$Qt\bin;$env:PATH"

cmake -G Ninja -B build -DCMAKE_BUILD_TYPE=Release "-DCMAKE_PREFIX_PATH=$Qt"
cmake --build build
if ($Test) {
    $env:QT_FORCE_STDERR_LOGGING = 1
    .\build\tests.exe
}

Remove-Item dist -Recurse -Force -ErrorAction Ignore
New-Item dist\qml\Winshell -ItemType Directory | Out-Null
Copy-Item build\winshell.exe, build\winshellw.exe dist
# For editors, the programs have it built in.
Copy-Item build\qml\Winshell\* dist\qml\Winshell -Include qmldir, *.qmltypes, *.qml
windeployqt --release --no-translations --no-compiler-runtime --qmldir shell --qmldir scripts dist\winshell.exe | Out-Null
$runtime = Get-ChildItem "$studio\VC\Redist\MSVC\*\x64\Microsoft.VC*.CRT" -Directory | Sort-Object { [version]($_.FullName -replace '.*\\MSVC\\([\d.]+)\\.*', '$1') } | Select-Object -Last 1
Copy-Item "$runtime\*.dll" dist
Copy-Item LICENSE, README.md, docs, examples, shell dist -Recurse

$size = (Get-ChildItem dist -Recurse -File | Measure-Object Length -Sum).Sum / 1MB
"dist, {0:n0} MB" -f $size
