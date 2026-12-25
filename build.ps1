# Builds everything:  .\build.ps1          Engine tests only:  .\build.ps1 -EngineOnly
param([switch]$EngineOnly)
$vs = & "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -property installationPath
if (-not $vs) { throw "Visual Studio Build Tools not found" }
$cmake = "$vs\Common7\Tools\..\IDE\CommonExtensions\Microsoft\CMake"
$dir  = if ($EngineOnly) { "build\engine" } else { "build\app" }
$app  = if ($EngineOnly) { "OFF" } else { "ON" }
cmd /c "`"$vs\VC\Auxiliary\Build\vcvars64.bat`" >nul && `"$cmake\CMake\bin\cmake.exe`" -S `"$PSScriptRoot`" -B `"$PSScriptRoot\$dir`" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_MAKE_PROGRAM=`"$cmake\Ninja\ninja.exe`" -DBUILD_APP=$app && `"$cmake\CMake\bin\cmake.exe`" --build `"$PSScriptRoot\$dir`""
exit $LASTEXITCODE
