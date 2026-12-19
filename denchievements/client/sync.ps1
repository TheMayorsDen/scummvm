param([switch]$Watch, [switch]$SetKey)

$base    = "https://denchievements.operationmossley.workers.dev"
$keyFile = "$env:APPDATA\Denchievements\key.txt"
$ini     = "$env:APPDATA\ScummVM\scummvm.ini"

if ($SetKey -or -not (Test-Path $keyFile)) {
    New-Item -ItemType Directory -Force (Split-Path $keyFile) | Out-Null
    $secure = Read-Host "Paste your Denchievements API key" -AsSecureString
    $secure | ConvertFrom-SecureString | Set-Content $keyFile
    Write-Host "Key saved (encrypted for your Windows account)."
}

$secure = Get-Content $keyFile | ConvertTo-SecureString
$bstr   = [Runtime.InteropServices.Marshal]::SecureStringToBSTR($secure)
$key    = [Runtime.InteropServices.Marshal]::PtrToStringAuto($bstr)
$headers = @{ Authorization = "Bearer $key" }

try {
    $me = Invoke-RestMethod "$base/api/me" -Headers $headers
} catch {
    Write-Host "API key rejected. Run again with -SetKey to enter a new one."
    exit 1
}
Write-Host "Signed in as $($me.name)"

$sent = @{}

function Sync-Unlocks {
    if (-not (Test-Path $ini)) { Write-Host "scummvm.ini not found"; return }
    $text = Get-Content $ini -Raw
    foreach ($chunk in ($text -split '(?m)^(?=\[)')) {
        $g = [regex]::Match($chunk, '(?m)^gameid=(.+?)\s*$').Groups[1].Value
        if (-not $g) { continue }
        foreach ($m in [regex]::Matches($chunk, '(?m)^vmach_(\w+)=true')) {
            $id = $m.Groups[1].Value
            if ($sent.ContainsKey("$g/$id")) { continue }
            $body = @{ game = $g; id = $id } | ConvertTo-Json -Compress
            try {
                $r = Invoke-RestMethod -Method Post "$base/api/unlock" -Headers $headers -ContentType "application/json" -Body $body
                $sent["$g/$id"] = $true
                if ($r.new) { Write-Host "NEW: $($r.title) (+$($r.points))" }
            } catch {
                Write-Host "Skipped $g/$id (server said no)"
                $sent["$g/$id"] = $true
            }
        }
    }
}

if ($Watch) {
    Write-Host "Watching for new unlocks. Press Ctrl+C to stop."
    while ($true) { Sync-Unlocks; Start-Sleep -Seconds 20 }
} else {
    Sync-Unlocks
    Write-Host "Done. Profile: $base/u/$([uri]::EscapeDataString($me.name))"
}
