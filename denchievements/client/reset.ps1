# Resets all local Denchievements progress (unlocks and counters) in scummvm.ini.
$ini = Join-Path $env:APPDATA "ScummVM\scummvm.ini"

if (Get-Process scummvm -ErrorAction SilentlyContinue) {
    Write-Host "ScummVM is still running. Quit it from inside the game, then run this again." -ForegroundColor Red
    Read-Host "Press Enter to close"
    exit 1
}
if (-not (Test-Path $ini)) {
    Write-Host "scummvm.ini not found." -ForegroundColor Red
    Read-Host "Press Enter to close"
    exit 1
}

$lines = Get-Content $ini
$found = @($lines | Where-Object { $_ -match '^vmach_(?!sets=|log=)' })
Write-Host "Found $($found.Count) saved unlock/progress entries."
if ($found.Count -eq 0) { Read-Host "Nothing to reset. Press Enter to close"; exit 0 }

$ans = Read-Host "Type YES to erase them all (a backup is made first)"
if ($ans -ne "YES") { Write-Host "Cancelled. Nothing changed."; Read-Host "Press Enter to close"; exit 0 }

$backup = "$ini.backup-" + (Get-Date -Format "yyyyMMdd-HHmmss")
Copy-Item $ini $backup
$lines | Where-Object { $_ -notmatch '^vmach_(?!sets=|log=)' } | Set-Content $ini
Write-Host "Done. Progress erased." -ForegroundColor Green
Write-Host "Backup saved as: $backup"
Read-Host "Press Enter to close"
