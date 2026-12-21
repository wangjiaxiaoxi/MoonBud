# Local build only. Never flashes or opens the serial port.
param([switch]$Menuconfig, [switch]$RunHostTests)
$ErrorActionPreference='Stop'
Push-Location $PSScriptRoot
try {
  if (Test-Path .sdk\esp-idf-v5.5.4\tools\idf.py) { . .\tools\project-env.ps1 }
  if (!$env:IDF_PATH) { throw 'Run inside the ESP-IDF 5.5.4 PowerShell environment.' }
  if ($RunHostTests) {
    & .\tests\run.ps1
    & .\components\voice_learning\tests\check.ps1
    & .\components\voice_learning\tests\wifi_recover022.ps1
  }
  $idf = Join-Path $env:IDF_PATH 'tools\idf.py'
  if ($Menuconfig) {
    python $idf menuconfig
    if ($LASTEXITCODE -ne 0) { throw 'menuconfig failed' }
  }
  python $idf build
  if ($LASTEXITCODE -ne 0) { throw 'Build failed' }
  python $idf merge-bin -o moonbud-merged.bin
  if ($LASTEXITCODE -ne 0) { throw 'merge-bin failed' }
  python .\tools\validate.py
  if ($LASTEXITCODE -ne 0) { throw 'Image validation failed' }
} finally { Pop-Location }
