param([string]$Exe, [string]$Control, [string]$Rom, [string]$Special, [string]$Shot, [int]$Seconds = 32)
# Runs the test ROM with an SFG in slot 2, hidden and silent, and keeps a screenshot. Only the process started here is stopped.
. $Control
$root = Join-Path (Split-Path $Shot) ("root-" + [IO.Path]::GetFileNameWithoutExtension($Shot))
New-Item -ItemType Directory -Force $root | Out-Null
$argv = @('/machine', '"MSX2+ - C-BIOS"', '/rom1', "`"$Rom`"", '/special2', "`"$Special`"", '/rootdir', "`"$root`"", '/hidden')
$p = Start-Process -FilePath $Exe -ArgumentList $argv -WorkingDirectory (Split-Path $Exe) -PassThru
$null = $p.Handle
try {
    $h = Find-BlueMsxWindow $p
    if ($h -eq [IntPtr]::Zero) { "no window; exit code $($p.ExitCode)"; exit 1 }
    Start-Sleep -Seconds $Seconds
    $before = Get-Date
    Invoke-BlueMsxMenu $h $BlueMsxMenu.Screenshot
    Start-Sleep -Seconds 2
    $img = Get-ChildItem -Path $root -Recurse -Include *.png, *.bmp | Where-Object { $_.LastWriteTime -gt $before } | Select-Object -First 1
    if (-not $img) { "no screenshot"; exit 1 }
    Move-Item -Force $img.FullName $Shot
    "$Special -> $(Split-Path -Leaf $Shot); visible windows $([BlueMsxControl]::VisibleWindows([uint32]$p.Id))"
}
finally { if (-not $p.HasExited) { Stop-Process -Id $p.Id -Force -Confirm:$false } }
