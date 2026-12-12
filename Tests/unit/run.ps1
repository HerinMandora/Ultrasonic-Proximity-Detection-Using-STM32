[CmdletBinding()]
param()

$ErrorActionPreference = 'Stop'
$project = (Resolve-Path (Join-Path $PSScriptRoot '../..')).Path
$portable = Join-Path $project 'Firmware/Application/Portable'
$platform = Join-Path $project 'Firmware/Application/Platform'
$mock = Join-Path $PSScriptRoot 'mock'
$generated = Join-Path $project 'Firmware/Core/Inc'
$build = Join-Path $project 'Tests/Build/native'
New-Item -ItemType Directory -Force -Path $build | Out-Null
$sources = @(
    (Join-Path $PSScriptRoot 'controller_tests.c')
    (Join-Path $PSScriptRoot 'controller_app_tests.c')
    (Join-Path $platform 'app.c')
    (Join-Path $portable 'safety.c')
    (Join-Path $platform 'ultrasonic.c')
)
$exe = Join-Path $build 'controller_tests.exe'

Push-Location -LiteralPath $build
try {
    $gcc = Get-Command gcc.exe -CommandType Application -ErrorAction SilentlyContinue
    if ($gcc) {
        & $gcc.Source -std=c11 -O2 -Wall -Wextra -Wpedantic -Werror -I $mock -I $portable -I $platform -I $generated @sources -o $exe
    } else {
        $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio/Installer/vswhere.exe'
        if (-not (Test-Path -LiteralPath $vswhere -PathType Leaf)) {
            throw 'Install Visual Studio C++ build tools or put native gcc.exe on PATH.'
        }
        $vsRoot = & $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
        if (-not $vsRoot) {
            throw 'No Visual Studio x64 C compiler was found.'
        }
        $vcvars = Join-Path $vsRoot 'VC/Auxiliary/Build/vcvars64.bat'
        $quotedSources = ($sources | ForEach-Object { '"' + $_ + '"' }) -join ' '
        $batch = Join-Path $build 'build-msvc.bat'
        Set-Content -LiteralPath $batch -Encoding ascii -Value @(
            '@echo off'
            "call `"$vcvars`" >nul"
            'if errorlevel 1 exit /b 1'
            "cl.exe /std:c11 /O2 /W4 /WX /nologo /I`"$mock`" /I`"$portable`" /I`"$platform`" /I`"$generated`" $quotedSources /Fe:`"$exe`""
            'exit /b %errorlevel%'
        )
        & cmd.exe /d /c $batch
    }
    if ($LASTEXITCODE -ne 0) {
        throw "Native C build failed with exit code $LASTEXITCODE."
    }
    & $exe
    if ($LASTEXITCODE -ne 0) {
        throw "Native C tests failed with exit code $LASTEXITCODE."
    }
} finally {
    Pop-Location
}
