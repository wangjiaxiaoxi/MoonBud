# Input is raw PCM16 LE mono 16 kHz on stdin, never a microphone or disk file.
$ErrorActionPreference = "Stop"
[Console]::OutputEncoding = [Text.UTF8Encoding]::new($false)
Add-Type -AssemblyName System.Speech
$zh = [Globalization.CultureInfo]::GetCultureInfo("zh-CN")
$engine = [System.Speech.Recognition.SpeechRecognitionEngine]::new($zh)
$stream = [IO.MemoryStream]::new()
try {
    [Console]::OpenStandardInput().CopyTo($stream)
    if ($stream.Length -lt 6400 -or $stream.Length -gt 192000 -or ($stream.Length % 2)) { throw "Invalid input" }
    $stream.Position=0
    $audio = [System.Speech.AudioFormat.SpeechAudioFormatInfo]::new(16000, [System.Speech.AudioFormat.AudioBitsPerSample]::Sixteen, [System.Speech.AudioFormat.AudioChannel]::Mono)
    $engine.SetInputToAudioStream($stream, $audio)
    $manifest = Get-Content -Raw -Encoding UTF8 -LiteralPath (Join-Path $PSScriptRoot "..\assets\lessons.json") | ConvertFrom-Json
    $words = @($manifest.cards | ForEach-Object { $_.glyph; $_.aliases } | Where-Object { $_ -notmatch '^[0-9]+$' } | Select-Object -Unique)
    $words += @("一个字","下一个","下一张","再来一个","换一个","再说一次","再来一次","再读一遍","我不知道","怎么读","教我","我会了","考考我","再考一个","猜一猜","我想数数","数一数","休息","不玩了","结束","暂停","你好","小星星","我想学形状")
    $lead = [System.Speech.Recognition.Choices]::new([string[]]@("我看到","我看见","我看到了","我看见了","我想学","我喜欢","我想看","我认识","这是","教我","我想听","我知道","我想要","有一只","天上有","我有"))
    $tail = [System.Speech.Recognition.Choices]::new([string[]]@("了","啦","呢","呀","啊","吧","哦","吗","怎么写","怎么读"))
    $body = [System.Speech.Recognition.Choices]::new([string[]]$words)
    $phrase = [System.Speech.Recognition.GrammarBuilder]::new()
    $phrase.Culture = $zh
    $phrase.Append($lead,0,1)
    $phrase.Append($body)
    $phrase.Append($tail,0,1)
    $grammar = [System.Speech.Recognition.Grammar]::new($phrase)
    $grammar.Name = 'cards'
    $engine.LoadGrammar($grammar)
    # Include local dictation only when an adult explicitly enabled free-form intent matching.
    if ($env:MOONBUD_DICTATION -eq "1") {
        try {
            $dictation = [System.Speech.Recognition.DictationGrammar]::new()
            $dictation.Name = 'dictation'
            $dictation.Weight = 0.25
            $engine.LoadGrammar($dictation)
        } catch { }
    }
    $result = $engine.Recognize([TimeSpan]::FromSeconds(6))
    if ($null -ne $result) {
        [Console]::Write((@{ text=$result.Text; confidence=[double]$result.Confidence } | ConvertTo-Json -Compress))
    } else { [Console]::Write('{}') }
} finally {
    $engine.Dispose()
    [Array]::Clear($stream.GetBuffer(),0,[int]$stream.Length)
    $stream.Dispose()
}
