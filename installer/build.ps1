# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Kordoff @ Cars Done
# Makes the one-file Windows installer ..\out\installer\NBT-Evo-ID4-Installer-<version>.exe
#   pip install -r requirements.txt
#   python make_package.py
#   powershell -ExecutionPolicy Bypass -File build.ps1
param([string]$Python = 'python')
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot
$out = "$root\out\installer"
if (-not (Test-Path "$out\package\package.json")) { throw 'No package yet: run make_package.py first' }
$version = (Get-Content "$out\package\package.json" -Raw | ConvertFrom-Json).version -replace '[^\w.]+', '-'
$name = "NBT-Evo-ID4-Installer-$version"
$licences = foreach ($file in 'LICENSE.md', 'LICENSE-GPL-3.0.txt', 'GPL-PERMISSIONS.md', 'NOTICE.md', 'THIRD-PARTY-LICENSES.txt', 'THIRD-PARTY-LICENSES-INSTALLER.txt') {
    '--add-data'; "$root\$file;licences"
}
$ErrorActionPreference = 'Continue'     # PyInstaller writes its progress to stderr
& $Python -m PyInstaller --noconfirm --clean --onefile --windowed --name $name --icon "$PSScriptRoot\assets\installer.ico" `
    --add-data "$PSScriptRoot\assets;assets" --add-data "$out\package;package" @licences `
    --exclude-module PIL --distpath $out --workpath "$out\build" --specpath "$out\build" "$PSScriptRoot\app.py"
if ($LASTEXITCODE -ne 0) { throw 'PyInstaller failed' }
Get-FileHash "$out\$name.exe" | Format-List Path, Hash
