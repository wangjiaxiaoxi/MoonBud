# Dot-source from the MoonBud root, e.g. . .\tools\project-env.ps1
$ErrorActionPreference = 'Stop'
$project = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$sdk = Join-Path $project '.sdk'
if (!(Test-Path "$sdk\esp-idf-v5.5.4\tools\idf.py")) { throw 'Activate ESP-IDF 5.5.4 or prepare the project-local SDK first.' }
$env:TEMP = $env:TMP = "$sdk\tmp"
$env:PIP_CACHE_DIR = "$sdk\cache\pip"
$env:PIP_DISABLE_PIP_VERSION_CHECK = '1'
$env:IDF_TOOLS_PATH = "$sdk\tools"
$env:IDF_COMPONENT_CACHE_PATH = "$sdk\cache\esp"
$env:IDF_PATH = "$sdk\esp-idf-v5.5.4"
$env:IDF_PYTHON_ENV_PATH = "$sdk\py"
$env:IDF_VERSION = '5.5'
$env:ESP_IDF_VERSION = '5.5'
$env:PYTHONDONTWRITEBYTECODE = '1'
$env:ZIG_LOCAL_CACHE_DIR = "$sdk\cache\zig-l"
$env:ZIG_GLOBAL_CACHE_DIR = "$sdk\cache\zig-g"
$env:PYTHONUTF8 = '1'
$env:ESP_ROM_ELF_DIR = "$sdk\tools\tools\esp-rom-elfs\20241011"
$env:IDF_GITHUB_ASSETS = 'dl.espressif.cn/github_assets'
$bins = @()
foreach ($name in 'xtensa-esp-elf-gcc.exe','esp32ulp-elf-as.exe','cmake.exe','ninja.exe') {
  $exe = Get-ChildItem -Path "$sdk\tools\tools" -Recurse -Filter $name -File | Select-Object -First 1
  if (!$exe) { throw "Missing SDK tool $name" }
  $bins += $exe.DirectoryName
}
$env:Path = "$sdk\py\Scripts;$env:IDF_PATH\tools;" + ($bins -join ';') + ";" + $env:Path
