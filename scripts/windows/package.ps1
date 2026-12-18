# Run from PowerShell with MSYS2 UCRT64 Qt, compiler runtimes and NSIS installed.
param(
    [string]$Build = "$env:LOCALAPPDATA\SuperdayDev\release",
    [string]$GpuBuild = "$env:LOCALAPPDATA\SuperdayDev\accelerator",
    [string]$Kit = "$env:LOCALAPPDATA\msys64\ucrt64",
    [string]$Destination = "$env:LOCALAPPDATA\SuperdayDev\windows-release"
)
$ErrorActionPreference = 'Stop'
$env:Path = "$Kit\bin;$env:Path"
$root = (Resolve-Path "$PSScriptRoot\..\..").Path
$stage = Join-Path $Destination ([guid]::NewGuid().ToString('N'))
$app = Join-Path $stage 'app'
New-Item -ItemType Directory -Path $app -Force | Out-Null
$helper = (Resolve-Path "$GpuBuild\superday-accelerator.exe").Path
Copy-Item -LiteralPath "$Build\superday.exe","$root\THIRD_PARTY_LICENSES.md" -Destination $app
Copy-Item -LiteralPath "$root\.deps\src\whisper.cpp\LICENSE" -Destination "$app\whisper-LICENSE.txt"
Copy-Item -LiteralPath "$Kit\share\licenses\vulkan-loader\LICENSE" -Destination "$app\vulkan-loader-LICENSE.txt"
& "$Kit\bin\windeployqt6.exe" --release --no-translations --verbose 0 --qmldir "$root\qml" "$app\superday.exe"
if ($LASTEXITCODE) { throw 'Qt deployment failed' }
Copy-Item -LiteralPath "$Build\superday-pdf.exe" -Destination $app
if (!(Test-Path "$app\imageformats\qsvg.dll") -or !(Test-Path "$app\Qt6Svg.dll")) {
    throw 'Qt SVG support is required for the provider logos. Install the matching Qt SVG package.'
}
foreach ($dll in 'libgcc_s_seh-1.dll','libstdc++-6.dll','libwinpthread-1.dll','libssl-4-x64.dll','libcrypto-4-x64.dll') {
    Copy-Item "$Kit\bin\$dll" -Destination $app
}
# Uninstall only the files shipped by this installer, preserving any user files.
$manifest = "$stage\uninstall.nsh"
$commands = foreach ($file in (Get-ChildItem -File -Recurse -LiteralPath $app)) {
    'Delete "$INSTDIR\' + $file.FullName.Substring($app.Length + 1) + '"'
}
$commands += foreach ($dir in (Get-ChildItem -Directory -Recurse -LiteralPath $app | Sort-Object FullName -Descending)) {
    'RMDir "$INSTDIR\' + $dir.FullName.Substring($app.Length + 1) + '"'
}
$commands | Set-Content -LiteralPath $manifest -Encoding UTF8
$out = Join-Path $Destination 'Superday-Setup.exe'
& "$Kit\bin\makensis.exe" -V2 "-DAPP=$app" "-DHELPER=$helper" "-DLOADER=$Kit\bin\vulkan-1.dll" "-DMANIFEST=$manifest" "-DOUTPUT=$out" "$PSScriptRoot\Superday.nsi"
if ($LASTEXITCODE) { throw 'NSIS packaging failed' }
Get-Item -LiteralPath $out
