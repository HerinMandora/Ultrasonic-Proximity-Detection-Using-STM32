[CmdletBinding()]
param(
    [string]$IdeRoot = $env:STM32CUBEIDE_ROOT,
    [ValidateSet("Release", "Debug")]
    [string]$Configuration = "Release"
)

$ErrorActionPreference = "Stop"
$firmware = $PSScriptRoot
$project = "STM32_Robotic_Safety"
$build = Join-Path $firmware "Build"

if (-not $IdeRoot) {
    $registry = @(
        "HKLM:\SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall",
        "HKLM:\SOFTWARE\WOW6432Node\Microsoft\Windows\CurrentVersion\Uninstall",
        "HKCU:\SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall"
    )
    $installation = Get-ChildItem $registry -ErrorAction SilentlyContinue |
        Get-ItemProperty |
        Where-Object { $_.DisplayName -match "STM32CubeIDE" -and $_.InstallLocation } |
        Sort-Object { [version]$_.DisplayVersion } -Descending |
        Select-Object -First 1
    if ($installation) {
        $IdeRoot = $installation.InstallLocation.Trim('"')
    }
    if (-not $IdeRoot) {
        throw "Set STM32CUBEIDE_ROOT or pass -IdeRoot to locate STM32CubeIDE."
    }
}

if (-not (Test-Path -LiteralPath (Join-Path $IdeRoot "stm32cubeidec.exe"))) {
    $IdeRoot = Join-Path $IdeRoot "STM32CubeIDE"
}
$launcher = Join-Path $IdeRoot "stm32cubeidec.exe"
if (-not (Test-Path -LiteralPath $launcher)) {
    throw "STM32CubeIDE command-line launcher does not exist at $launcher."
}

$toolchains = Get-ChildItem (Join-Path $IdeRoot "plugins\com.st.stm32cube.ide.mcu.externaltools.gnu-tools-for-stm32.*\tools\bin\arm-none-eabi-objcopy.exe") |
    Sort-Object FullName -Descending
if (-not $toolchains) {
    throw "ARM GNU tools are missing from $IdeRoot."
}
$armBin = $toolchains[0].DirectoryName
New-Item -ItemType Directory -Path $build -Force | Out-Null
$log = Join-Path $build ("build-{0}.log" -f $Configuration.ToLowerInvariant())
$workspace = Join-Path (Split-Path -Parent $firmware) ".build/ide-workspace"
$started = [DateTime]::UtcNow
$ideArgs = @(
    "--launcher.suppressErrors", "-nosplash", "-application",
    "org.eclipse.cdt.managedbuilder.core.headlessbuild",
    "-data", $workspace, "-import", $firmware,
    "-cleanBuild", "$project/$Configuration", "-no-indexer", "-printErrorMarkers"
)
# An older PowerShell may wrap stderr as ErrorRecords. Use the executable exit code.
$nativePreference = $ErrorActionPreference
try {
    $ErrorActionPreference = "Continue"
    & $launcher @ideArgs 2>&1 | Tee-Object -FilePath $log
    $buildExit = $LASTEXITCODE
} finally {
    $ErrorActionPreference = $nativePreference
}
if ($buildExit -ne 0) {
    throw "CubeIDE build failed ($buildExit). See $log."
}

$built = Join-Path $firmware "$Configuration/$project"
foreach ($extension in @("elf", "map")) {
    $file = Get-Item -LiteralPath "$built.$extension"
    if ($file.Length -eq 0 -or $file.LastWriteTimeUtc -lt $started.AddSeconds(-2)) {
        throw "Expected a fresh $extension from CubeIDE. See $log."
    }
}

# Keep distinct Debug and Release images when either configuration is rebuilt.
$outputName = $project
if ($Configuration -eq "Debug") {
    $outputName += "_Debug"
}
$output = Join-Path $build $outputName
$objcopy = Join-Path $armBin "arm-none-eabi-objcopy.exe"
& $objcopy -O ihex "$built.elf" "$output.hex"
if ($LASTEXITCODE -ne 0) { throw "Intel HEX conversion failed." }
& $objcopy -O binary "$built.elf" "$output.bin"
if ($LASTEXITCODE -ne 0) { throw "Binary conversion failed." }
Copy-Item -LiteralPath "$built.elf" -Destination "$output.elf" -Force
Copy-Item -LiteralPath "$built.map" -Destination "$output.map" -Force
$size = Join-Path $armBin "arm-none-eabi-size.exe"
& $size "$output.elf" | Tee-Object -FilePath (Join-Path $build ("size-{0}.log" -f $Configuration.ToLowerInvariant()))
if ($LASTEXITCODE -ne 0) { throw "Firmware section size calculation failed." }
Get-FileHash -Algorithm SHA256 "$output.elf", "$output.hex", "$output.bin", "$output.map" |
    Select-Object @{Name="File"; Expression={Split-Path -Leaf $_.Path}}, Hash |
    Format-Table -AutoSize | Out-String -Width 150 |
    Set-Content -LiteralPath "$output.sha256.txt" -Encoding ascii
