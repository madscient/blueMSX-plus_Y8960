param(
    [Parameter(Mandatory = $true)][string]$Exe,     # blueMSX+.exe of the tree under test
    [Parameter(Mandatory = $true)][string]$Rom,     # built by make-pcmtest.py
    [Parameter(Mandatory = $true)][string]$Wav,     # where the recording goes
    [string]$Root = (Join-Path ([IO.Path]::GetTempPath()) "bluemsx-pcmtest"),
    [int]$Seconds = 32                              # boot plus the 14 steps
)

# Runs pcmtest.rom through run-sndtest.ps1, in a settings directory of its own
# whose only setting mutes the machine's keyboard channel: the machine's PPI
# sounds its own key click with every write the 1-bit sound steps make, and
# would add to the cartridge's. Then judge the recording with
# analyze-pcmtest.py.

New-Item -ItemType Directory -Force $Root | Out-Null
Set-Content -Encoding Ascii -Path (Join-Path $Root "bluemsx.ini") -Value @(
    "[config]",
    "sound.mixerChannel.MIXER_CHANNEL_KEYBOARD.enable=no"
)

& (Join-Path $PSScriptRoot "run-sndtest.ps1") -Exe $Exe -Rom $Rom -Wav $Wav -Root $Root -Seconds $Seconds
exit $LASTEXITCODE
