# Merges the play log on the Desktop into vmach-data\ in the repo (objects, actions, rooms),
# commits and pushes it, then clears the log. Run automatically by the updater.
$repo    = Join-Path $HOME "scummvm"
$desktop = [Environment]::GetFolderPath("Desktop")
$log     = Join-Path $desktop "vmach_log.txt"
$dataDir = Join-Path $repo "vmach-data"

if (-not (Test-Path $log)) { Write-Host "No play log found - nothing to save."; return }
$lines = @(Get-Content $log -Encoding UTF8)
if ($lines.Count -eq 0) { Write-Host "Play log is empty."; return }
New-Item -ItemType Directory -Force $dataDir | Out-Null

$script:games = @{}

function Get-Game($g) {
    if ($script:games.ContainsKey($g)) { return $script:games[$g] }
    $o = @{}; $a = @{}; $r = @{}
    $fo = Join-Path $dataDir "${g}_objects.tsv"
    if (Test-Path $fo) {
        foreach ($l in Get-Content $fo -Encoding UTF8) {
            $f = $l -split "`t"
            if ($f.Count -ge 4) {
                $rooms = @{}
                foreach ($x in ($f[2] -split ",")) { if ($x) { $rooms[$x] = 1 } }
                $o[$f[0]] = @{ name = $f[1]; rooms = $rooms; pickup = ($f[3] -eq "1") }
            }
        }
    }
    $fa = Join-Path $dataDir "${g}_actions.tsv"
    if (Test-Path $fa) {
        foreach ($l in Get-Content $fa -Encoding UTF8) {
            $f = $l -split "`t"
            if ($f.Count -ge 8) {
                $egos = @{}; foreach ($x in ($f[5] -split ",")) { if ($x) { $egos[$x] = 1 } }
                $rooms = @{}; foreach ($x in ($f[6] -split ",")) { if ($x) { $rooms[$x] = 1 } }
                $a["$($f[0])|$($f[1])|$($f[3])"] = @{ verb = $f[0]; a = $f[1]; an = $f[2]; b = $f[3]; bn = $f[4]; egos = $egos; rooms = $rooms; count = [int]$f[7] }
            }
        }
    }
    $fr = Join-Path $dataDir "${g}_rooms.tsv"
    if (Test-Path $fr) {
        foreach ($l in Get-Content $fr -Encoding UTF8) {
            $f = $l -split "`t"
            if ($f.Count -ge 2) { $r[$f[0]] = [int]$f[1] }
        }
    }
    $script:games[$g] = @{ obj = $o; act = $a; room = $r }
    return $script:games[$g]
}

function Add-Obj($G, $id, $name, $room, $pickup) {
    if ($id -eq "0") { return }
    if (-not $G.obj.ContainsKey($id)) { $G.obj[$id] = @{ name = $name; rooms = @{}; pickup = $false } }
    $rec = $G.obj[$id]
    if ((-not $rec.name -or $rec.name -eq "-") -and $name -and $name -ne "-") { $rec.name = $name }
    if ($room) { $rec.rooms[[string]$room] = 1 }
    if ($pickup) { $rec.pickup = $true }
}

$game = "unknown"
foreach ($line in $lines) {
    if ($line -match '^VMACH ===== game (\S+) =====') { $game = $Matches[1]; continue }
    if ($line -notmatch '^VMACH ') { continue }
    $G = Get-Game $game
    if ($line -match '^VMACH room (\d+)$') {
        $k = $Matches[1]; $G.room[$k] = 1 + [int]$G.room[$k]
    }
    elseif ($line -match '^VMACH roomobj room=(\d+) id=(\d+) \((.*)\) state=(\d+)$') {
        Add-Obj $G $Matches[2] $Matches[3] $Matches[1] $false
    }
    elseif ($line -match '^VMACH item (\d+) = (.*)$') {
        Add-Obj $G $Matches[1] $Matches[2] $null $true
    }
    elseif ($line -match '^VMACH sentence verb=(\d+) A=(\d+) \((.*)\) B=(\d+) \((.*)\) ego=(\d+) room=(\d+)$') {
        $verb = $Matches[1]; $ia = $Matches[2]; $an = $Matches[3]; $ib = $Matches[4]; $bn = $Matches[5]; $ego = $Matches[6]; $rm = $Matches[7]
        if ($verb -eq "12") { continue }
        Add-Obj $G $ia $an $rm $false
        Add-Obj $G $ib $bn $rm $false
        $key = "$verb|$ia|$ib"
        if (-not $G.act.ContainsKey($key)) {
            $G.act[$key] = @{ verb = $verb; a = $ia; an = $an; b = $ib; bn = $bn; egos = @{}; rooms = @{}; count = 0 }
        }
        $rec = $G.act[$key]
        $rec.egos[$ego] = 1; $rec.rooms[$rm] = 1; $rec.count = $rec.count + 1
        if ($rec.an -eq "-" -and $an -ne "-") { $rec.an = $an }
        if ($rec.bn -eq "-" -and $bn -ne "-") { $rec.bn = $bn }
    }
}

foreach ($g in @($script:games.Keys)) {
    $G = $script:games[$g]
    $out = foreach ($id in ($G.obj.Keys | Sort-Object { [int]$_ })) {
        $rec = $G.obj[$id]
        "{0}`t{1}`t{2}`t{3}" -f $id, $rec.name, (($rec.rooms.Keys | Sort-Object { [int]$_ }) -join ","), $(if ($rec.pickup) { 1 } else { 0 })
    }
    Set-Content (Join-Path $dataDir "${g}_objects.tsv") $out -Encoding UTF8
    $out = foreach ($key in ($G.act.Keys | Sort-Object)) {
        $rec = $G.act[$key]
        "{0}`t{1}`t{2}`t{3}`t{4}`t{5}`t{6}`t{7}" -f $rec.verb, $rec.a, $rec.an, $rec.b, $rec.bn, (($rec.egos.Keys | Sort-Object { [int]$_ }) -join ","), (($rec.rooms.Keys | Sort-Object { [int]$_ }) -join ","), $rec.count
    }
    Set-Content (Join-Path $dataDir "${g}_actions.tsv") $out -Encoding UTF8
    $out = foreach ($k in ($G.room.Keys | Sort-Object { [int]$_ })) { "{0}`t{1}" -f $k, $G.room[$k] }
    Set-Content (Join-Path $dataDir "${g}_rooms.tsv") $out -Encoding UTF8
    Write-Host ("Saved {0}: {1} objects, {2} actions, {3} rooms" -f $g, $G.obj.Count, $G.act.Count, $G.room.Count)
}

Remove-Item $log -ErrorAction SilentlyContinue

Set-Location $repo
cmd /c "git add vmach-data 2>&1" | Out-Null
cmd /c "git commit -m ""Play data $(Get-Date -Format 'yyyy-MM-dd HH:mm')"" 2>&1" | Out-Null
$push = cmd /c "git push origin achievements 2>&1"
if ($LASTEXITCODE -eq 0) { Write-Host "Play data saved to GitHub." -ForegroundColor Green }
else { Write-Host "Saved locally; the upload will be retried next time." }
