# Produce only the project's fixed phrases. No microphone, temporary file or network.
$ErrorActionPreference = "Stop"
Add-Type -AssemblyName System.Speech
$manifest = Get-Content -Raw -Encoding UTF8 -LiteralPath (Join-Path $PSScriptRoot "lessons.json") | ConvertFrom-Json
$sentences = @($manifest.cards | ForEach-Object { $_.voice })
$sentences += @($manifest.prompts.PSObject.Properties | ForEach-Object { $_.Value })
$games = Get-Content -Raw -Encoding UTF8 -LiteralPath (Join-Path $PSScriptRoot "games.json") | ConvertFrom-Json
$sentences += @($games | ForEach-Object { $_.voice })
$synth = New-Object System.Speech.Synthesis.SpeechSynthesizer
$format = [System.Speech.AudioFormat.SpeechAudioFormatInfo]::new(16000, [System.Speech.AudioFormat.AudioBitsPerSample]::Sixteen, [System.Speech.AudioFormat.AudioChannel]::Mono)
$binary = [System.IO.BinaryWriter]::new([Console]::OpenStandardOutput())
try {
    $synth.SelectVoice("Microsoft Huihui Desktop")
    $synth.Rate = -1
    foreach ($sentence in $sentences) {
        $mem = [IO.MemoryStream]::new()
        try {
            $synth.SetOutputToAudioStream($mem,$format)
            $synth.Speak([string]$sentence)
            $synth.SetOutputToNull()
            $binary.Write([int]$mem.Length)
            $binary.Write($mem.ToArray())
        } finally { $mem.Dispose() }
    }
} finally {
    $binary.Dispose()
    $synth.Dispose()
}
