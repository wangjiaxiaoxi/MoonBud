# Host tests under the MoonBud project only. No real microphone, board, device ID or service.
$ErrorActionPreference='Stop'
Push-Location (Join-Path $PSScriptRoot '..')
try {
    . ..\..\tools\project-env.ps1
    $zig=Join-Path $sdk 'py\Lib\site-packages\ziglang\zig.exe'
    $cjson=Join-Path $env:IDF_PATH 'components\json\cJSON'
    $out=Join-Path $PSScriptRoot '.local'
    if (Test-Path -LiteralPath $out) {
        if ((Get-Item -LiteralPath $out).LinkType) { throw 'Test output may not be a link' }
    } else {
        New-Item -Path $out -ItemType Directory | Out-Null
    }
    foreach ($test in 'scan','core','xz','ptt','net','saved','session','transport','lane','http_result') {
        $argsList = @('cc','-std=gnu17','-Wall','-Wextra','-Werror','-O0','-I',$cjson,'-I','.\include','-I','.\tests\stubs',".\tests\$($test)_test.c")
        if ($test -in 'transport','lane') {
            $codec='..\..\managed_components\espressif__esp_audio_codec\include'
            foreach ($path in '', '\encoder','\encoder\impl','\decoder','\decoder\impl') {
                $argsList+=@('-I',"$codec$path")
            }
        }
        if ($test -in 'xz','session','transport') { $argsList+=@('.\xz_protocol.c',"$cjson\cJSON.c") }
        if ($test -eq 'ptt') { $argsList+=@('.\tests\voicebank_test.S','.\vl_net_model.c') }
        if ($test -eq 'net') { $argsList+=@('.\vl_net_model.c','.\vl_net_profile.c','.\xz_protocol.c',"$cjson\cJSON.c") }
        $binary=Join-Path $out "$($test)_test.exe"
        & $zig @argsList -o $binary
        if ($LASTEXITCODE -ne 0) { throw "Compile failed: $test" }
        & $binary
        if ($LASTEXITCODE -ne 0) { throw "Test failed: $test" }
    }
    node --test .\tests\bridge.test.cjs
    if ($LASTEXITCODE -ne 0) { throw 'Optional local bridge test failed' }
} finally { Pop-Location }
