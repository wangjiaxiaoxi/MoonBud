param([switch]$BridgeReplay)
$ErrorActionPreference='Stop'
Push-Location (Join-Path $PSScriptRoot '../..')
try {
  . .\tools\project-env.ps1
  $json=Join-Path $env:IDF_PATH 'components\json\cJSON'
  $zig=Join-Path $sdk 'py\Lib\site-packages\ziglang\zig.exe'
  $py=Join-Path $sdk 'py\Scripts\python.exe'
  $out=Join-Path $sdk 'check\live-tv'
  if(Test-Path $out){
    if((gi -LiteralPath $out).LinkType){throw 'Test output may not be a link'}
  }else{New-Item -ItemType Directory -Path $out | Out-Null}
  function ok($step) {if($LASTEXITCODE -ne 0){throw "$step failed ($LASTEXITCODE)"}}
  & $py -I -B .\tests\live_tv\fixtures.py
  ok 'synthetic fixtures'
  $common=@('cc','-std=c11','-O2','-UNDEBUG','-Wall','-Wextra','-Werror',"-I$out",'-Imain','-Itests','-Icomponents/voice_learning/include',"-I$json")
  $parse=@("$json\cJSON.c",'main/mb_tv.c','main/mb_tv_wire.c')
  $main=@('main/apps.c','main/system_setup.c','main/wifi_touch.c','main/aquarium.c','main/role.c','main/game.c','main/story_book.c','main/study.c','tests/prefs_test.c','main/prefs.c','main/view.c','main/expression.c','main/pictures.c','main/pcm.c')
  . .\tests\inflate.ps1
  & $zig @common @parse @main @inflate tests/live_tv/tv_test.c -o "$out\receiver.exe"
  ok 'C host compile'
  & "$out\receiver.exe"
  ok 'MTV1 parsing, configuration and app control'
  & $py -I -B .\tests\live_tv\runtime_inc.py
  ok 'Worker mock setup'
  & $zig @common @parse tests/live_tv/runtime_test.c -o "$out\worker.exe"
  ok 'Worker mock compile'
  & "$out\worker.exe"
  ok 'TV switch and stop worker mock'
  & $zig @common tests/live_tv/lan_test.c -o "$out\lan.exe"
  ok 'Wi-Fi lease mock compile'
  & "$out\lan.exe"
  ok 'Wi-Fi lease and lost link mock'
  & $py -I -B .\tests\live_tv\render.py
  ok 'RGB565 TV preview'
  if($BridgeReplay){
    & $py -I -B .\tests\live_tv\bridge_replay.py
    ok 'actual MoonTV sender loopback replay'
  }
} finally { Pop-Location }
