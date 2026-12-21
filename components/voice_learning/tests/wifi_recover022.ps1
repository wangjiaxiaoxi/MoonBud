$ErrorActionPreference='Stop'
Push-Location (Join-Path $PSScriptRoot '../../..')
try {
    . .\tools\project-env.ps1
    $v='components\voice_learning'
    $out=Join-Path $sdk 'check\wifi-recover022'
    if(Test-Path -LiteralPath $out){
        if((Get-Item -LiteralPath $out).LinkType){throw 'Unexpected test output link'}
    }else{New-Item -ItemType Directory -Path $out | Out-Null}
    $env:ZIG_LOCAL_CACHE_DIR=Join-Path $out 'zig-local'
    $env:TEMP=$env:TMP=$out
    $utf8=New-Object Text.UTF8Encoding($false)
    $wifi=[IO.File]::ReadAllText((Resolve-Path "$v\vl_wifi.c"))
    $stubs=[IO.File]::ReadAllText((Resolve-Path 'tests\live_tv\lan_test.c'))
    [IO.File]::WriteAllText("$out\lan_under_test.h",$wifi.Substring($wifi.IndexOf('static atomic_bool tracking,has_ip,connecting;')),$utf8)
    [IO.File]::WriteAllText("$out\wifi022_stubs.h",$stubs.Substring(0,$stubs.IndexOf('int main(void)')),$utf8)
    $zig=Join-Path $sdk 'py\Lib\site-packages\ziglang\zig.exe'
    $cc=@('cc','-std=gnu17','-O0','-UNDEBUG','-Wall','-Wextra','-Werror',"-I$out","-I$v\include")
    & $zig @cc "$v\tests\wifi_recover022_test.c" "$v\vl_net_model.c" -o "$out\recover.exe"
    if($LASTEXITCODE){throw 'Wi-Fi recovery mock compile failed'}
    & "$out\recover.exe"
    if($LASTEXITCODE){throw 'Wi-Fi recovery mock failed'}
    & $zig @cc 'tests/live_tv/lan_test.c' -o "$out\lan.exe"
    if($LASTEXITCODE){throw 'Wi-Fi original mock compile failed'}
    & "$out\lan.exe"
    if($LASTEXITCODE){throw 'Original Wi-Fi mock failed'}
}finally{Pop-Location}