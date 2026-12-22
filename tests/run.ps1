param([switch]$Community)
$ErrorActionPreference='Stop'
Push-Location (Join-Path $PSScriptRoot '..')
try {
  . .\tools\project-env.ps1
  $zig="$sdk\py\Lib\site-packages\ziglang\zig.exe"
  if (!(Test-Path $zig)) { $zig=(Get-Command zig).Source }
  $python="$sdk\py\Scripts\python.exe"
  if (!(Test-Path $python)) { $python=(Get-Command python).Source }
  New-Item -ItemType Directory -Force .sdk\check,.sdk\tmp | Out-Null
  $json="$sdk\esp-idf-v5.5.4\components\json\cJSON"
  . .\tests\inflate.ps1
  & $zig cc -std=c11 -O1 -UNDEBUG -Wall -Wextra -Werror -Imain tests/ota_stream_test.c -o .sdk/check/ota_stream_test.exe
  if ($LASTEXITCODE -ne 0) {throw 'OTA test build failed'}
  & .\.sdk\check\ota_stream_test.exe
  if ($LASTEXITCODE -ne 0) {throw 'OTA stream test failed'}
  & $zig cc -std=c11 -O1 -UNDEBUG -Wall -Wextra -Werror -Imain tests/xm_http_test.c -o .sdk/check/xm_http_test.exe
  if ($LASTEXITCODE -ne 0) {throw 'Ximalaya HTTP test build failed'}
  & .\.sdk\check\xm_http_test.exe
  if ($LASTEXITCODE -ne 0) {throw 'Ximalaya HTTP test failed'}
  if (Get-Command node -ErrorAction SilentlyContinue) {
    & node tests/xm_phone.cjs
    if ($LASTEXITCODE -ne 0) {throw 'Ximalaya phone form test failed'}
  }
  & $zig cc -std=c11 -O1 -UNDEBUG -Wall -Wextra -Werror -Imain -DLV_CONF_SKIP -DLV_USE_QRCODE=1 -Imanaged_components/lvgl__lvgl managed_components/lvgl__lvgl/src/libs/qrcode/qrcodegen.c main/ne_protocol.c -Icomponents/voice_learning/include "-I$json" "$json\cJSON.c" tests/ne_worker_test.c -o .sdk/check/ne_worker_test.exe
  if ($LASTEXITCODE -ne 0) {throw 'NetEase worker build failed'}
  & .\.sdk\check\ne_worker_test.exe
  if ($LASTEXITCODE -ne 0) {throw 'NetEase worker regression failed'}
  $renderMode=if($Community){'-DMB_COMMUNITY'}else{'-DMB_TEST_NE_TILES'}
  & $zig cc @inflate -std=c11 -O2 -UNDEBUG -Wall -Wextra -Werror -Imain -Itests $renderMode -DLV_CONF_SKIP -DLV_USE_QRCODE=1 -Imanaged_components/lvgl__lvgl managed_components/lvgl__lvgl/src/libs/qrcode/qrcodegen.c main/ne_protocol.c -Icomponents/voice_learning/include "-I$json" "$json\cJSON.c" main/mb_tv.c main/mb_tv_wire.c tests/main.c main/apps.c main/system_setup.c main/wifi_touch.c main/aquarium.c main/role.c main/game.c main/story_book.c main/study.c tests/prefs_test.c main/prefs.c main/view.c main/expression.c main/pictures.c main/pcm.c -o .sdk/check/host_test.exe
  if ($LASTEXITCODE -ne 0) {throw 'C host build failed'}
  & .\.sdk\check\host_test.exe
  if ($LASTEXITCODE -ne 0) {throw 'Host regression failed'}
  & $python -I -B -X utf8 next/pinyin_content/validate_pinyin.py --negative
  if ($LASTEXITCODE -ne 0) {throw 'Pinyin data verification failed'}
  if($Community){ return }
  & $python tests/preview.py
  if ($LASTEXITCODE -ne 0) {throw 'Preview failed'}
  & .\tests\live_tv\run.ps1
} finally {Pop-Location}
