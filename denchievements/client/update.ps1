# Denchievements one-click updater: pull latest code, build ScummVM, set up logging, sync unlocks.
$repo = Join-Path $HOME "scummvm"
$desktop = [Environment]::GetFolderPath("Desktop")
$ini = Join-Path $env:APPDATA "ScummVM\scummvm.ini"
Set-Location $repo

function Stop-Here($msg) {
    Write-Host ""
    Write-Host $msg -ForegroundColor Red
    Read-Host "Press Enter to close"
    exit 1
}

if (Get-Process scummvm -ErrorAction SilentlyContinue) {
    Stop-Here "ScummVM is still running. Quit it from inside the game, then run this again."
}

Write-Host "== 1/4 Getting the latest code ==" -ForegroundColor Cyan
$dirty = git status --porcelain
if ($dirty) {
    Write-Host "Local edits found; saving them aside first."
    git stash push -u -m "auto-stash before update" | Out-Host
}
cmd /c "git pull origin achievements 2>&1"
if ($LASTEXITCODE -ne 0) { Stop-Here "git pull failed. Copy the text above and send it to Claude." }

Write-Host ""
Write-Host "== Saving your play data ==" -ForegroundColor Cyan
& (Join-Path $repo "denchievements\client\archive.ps1")

Write-Host ""
Write-Host "== 2/4 Checking ScummVM settings ==" -ForegroundColor Cyan
if (Test-Path $ini) {
    $lines = Get-Content $ini
    $sets = ($repo -replace '\\','/') + "/vmach-sets"
    $log  = ($desktop -replace '\\','/') + "/vmach_log.txt"
    $idx = [array]::IndexOf($lines, '[scummvm]')
    if ($idx -ge 0) {
        $add = @()
        if (-not ($lines | Select-String '^vmach_sets=')) { $add += "vmach_sets=$sets" }
        $lines = @($lines | Where-Object { $_ -notmatch '^vmach_log=' })
        $add += "vmach_log=$log"
        $idx = [array]::IndexOf($lines, '[scummvm]')
        if ($add.Count -gt 0) {
            $lines = $lines[0..$idx] + $add + $lines[($idx+1)..($lines.Count-1)]
            Set-Content $ini $lines
            Write-Host "Added: $($add -join ', ')"
        } else { Write-Host "Settings already in place." }
    }
} else { Write-Host "scummvm.ini not found yet (run ScummVM once)." }

Write-Host ""
Write-Host "== 3/4 Building ScummVM ==" -ForegroundColor Cyan
$vswhere = Join-Path ${env:ProgramFiles(x86)} "Microsoft Visual Studio\Installer\vswhere.exe"
if (-not (Test-Path $vswhere)) { Stop-Here "Could not find Visual Studio (vswhere.exe)." }
$msbuild = & $vswhere -latest -products * -requires Microsoft.Component.MSBuild -find "MSBuild\**\Bin\MSBuild.exe" | Select-Object -First 1
if (-not $msbuild) { Stop-Here "Could not find MSBuild." }
$sln = Get-ChildItem (Join-Path $repo "build-msvc") -Filter *.sln | Select-Object -First 1
if (-not $sln) { Stop-Here "Could not find the solution in build-msvc." }
& $msbuild $sln.FullName /p:Configuration=Debug /p:Platform=x64 /m /v:minimal /nologo 2>&1 | Tee-Object -Variable buildOut | Select-Object -Last 25 | Out-Host
if ($LASTEXITCODE -ne 0) {
    $errs = $buildOut | Select-String ": error " | Select-Object -First 5
    Write-Host ""
    Write-Host "BUILD FAILED. First errors:" -ForegroundColor Red
    $errs | ForEach-Object { Write-Host $_.Line }
    Stop-Here "Send those lines to Claude."
}
Write-Host "Build OK." -ForegroundColor Green

Write-Host ""
Write-Host "== 4/4 Syncing unlocks to the website ==" -ForegroundColor Cyan
$keyFile = Join-Path $env:APPDATA "Denchievements\key.txt"
if (Test-Path $keyFile) {
    & (Join-Path $repo "denchievements\client\sync.ps1")
} else {
    Write-Host "No API key saved yet; skipping. (Run sync.ps1 once to set it up.)"
}

Write-Host ""
Write-Host "All done. Your play log will be written to: $desktop\vmach_log.txt" -ForegroundColor Green
$go = Read-Host "Start ScummVM now? (Y/N)"
if ($go -match '^[Yy]') {
    Start-Process (Join-Path $repo "build-msvc\Debugx64\scummvm.exe") -WorkingDirectory (Join-Path $repo "build-msvc\Debugx64")
}
