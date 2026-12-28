# Takes the casino out again. The game must be closed. Other mods stay. Copies from before the first installation remain
# in casino-backup; nothing is put back from there by itself.
param([Parameter(Mandatory)][string]$Mods, [Parameter(Mandatory)][string]$Game, [Parameter(Mandatory)][string]$Vicerpf, [Parameter(Mandatory)][string]$NameList, [string]$Layer = 'vodka')
$ErrorActionPreference = 'Stop'
$import = Join-Path $PSScriptRoot 'out'
$rpf = $Vicerpf
$names = $NameList
foreach ($f in $rpf, $names) { if (-not $f -or -not (Test-Path $f)) { throw 'Give the paths of vicerpf.exe and names.txt: -Vicerpf ... -NameList ...' } }
if (Get-Process vodka, game_scarlett_master -ErrorAction SilentlyContinue) { throw 'Close the game first.' }
function Get-Installed {
    $ErrorActionPreference = 'Continue'
    $out = & $rpf mod list --mods $Mods --layer $Layer
    if ($LASTEXITCODE) { throw 'vicerpf could not list the installed mods. Nothing was deleted.' }
    @($out | ForEach-Object { if ($_ -match '^\s*\d+\s+(\S+)\s') { $Matches[1] } })
}
foreach ($m in 'casino_props', 'vccasino', 'den') {
    if ($m -notin (Get-Installed)) { continue }
    $ErrorActionPreference = 'Continue'
    & $rpf mod uninstall $Game $m --mods $Mods --layer $Layer --names $names | Select-Object -Last 1
    $failed = $LASTEXITCODE
    $ErrorActionPreference = 'Stop'
    if ($failed) { throw "vicerpf could not uninstall $m. The packs stay where they are, so the game keeps working." }
}
$listFile = Join-Path $Mods 'casino-installed.txt'
$ours = @(if (Test-Path $listFile) { Get-Content $listFile })
foreach ($n in @($ours | ForEach-Object { ($_ -split ' ')[0] } | Select-Object -Unique)) {
    $file = Join-Path $Mods "rpf\pack\$n\$n.rpf"
    if (-not (Test-Path $file)) { continue }
    if ("$n $((Get-FileHash $file).Hash)" -notin $ours) { Write-Host "The pack '$n' isn't the casino's any more: left alone"; continue }
    Remove-Item $file -Force -Confirm:$false
    if (-not (Get-ChildItem (Split-Path $file))) { Remove-Item (Split-Path $file) -Confirm:$false }
}
foreach ($f in 'casino-installed.txt', 'Casino.asi') { $p = Join-Path $Mods $f; if (Test-Path $p) { Remove-Item $p -Force -Confirm:$false } }
$before = Join-Path $Mods 'casino-backup\mods-folder-before.txt'
$dll = Join-Path $Mods 'vicerpf_mods.dll'
if ((Test-Path $dll) -and (Test-Path $before) -and ('vicerpf_mods.dll' -notin (Get-Content $before)) -and -not (Get-Installed)) {
    Remove-Item $dll -Force -Confirm:$false  # it came with the casino, and nothing else uses it
}
$kept = @(Get-ChildItem $Mods -Recurse -Filter '*.kept' -ErrorAction SilentlyContinue)
if ($kept) { Write-Host 'vicerpf set these files of yours aside; rename them back if you want them:'; $kept.FullName }
Write-Host 'The casino is out.'
