# Run from the project root with PowerShell 7. Uses only synthetic records.
$ErrorActionPreference='Stop'
. .\tools\project-env.ps1
New-Item -ItemType Directory -Force .sdk\check | Out-Null
$mb="$sdk\esp-idf-v5.5.4\components\mbedtls\mbedtls"
$src=@('aes','gcm','cipher','cipher_wrap','block_cipher','constant_time','platform_util','platform') | ForEach-Object {"$mb\library\$_.c"}
& "$sdk\py\Lib\site-packages\ziglang\zig.exe" cc -std=c11 -O1 -UNDEBUG -Imain -Itests "-I$mb\include" "-I$mb\library" "-I$sdk\esp-idf-v5.5.4\components\json\cJSON" '-DMBEDTLS_CONFIG_FILE="ne_crypto_config.h"' @src tests/ne_store_test.c -o .sdk/check/ne_store_test.exe
if($LASTEXITCODE -ne 0){throw 'Crypto test build failed'}
& .\.sdk\check\ne_store_test.exe
if($LASTEXITCODE -ne 0){throw 'Crypto test failed'}
