# Installs the whole casino in the mods folder: the mod, the casino props, the interior, and vicerpf's mod loader
# (which turns off the game's check on changed game files). The game must be closed.
# What was there before is copied to casino-backup the first time. uninstall.ps1 takes the casino out again.
param([Parameter(Mandatory)][string]$Mods, [Parameter(Mandatory)][string]$Game, [Parameter(Mandatory)][string]$Vicerpf, [Parameter(Mandatory)][string]$NameList, [string]$Loader, [string]$Layer = 'vodka')
$ErrorActionPreference = 'Stop'
$import = Join-Path $PSScriptRoot 'out'
$rpf = $Vicerpf
$names = $NameList
foreach ($f in $rpf, $names) { if (-not $f -or -not (Test-Path $f)) { throw 'Give the paths of vicerpf.exe and names.txt: -Vicerpf ... -NameList ...' } }
if (-not (Test-Path (Join-Path $Mods 'ViceHook.dll'))) { throw "There is no ViceHook.dll in $Mods." }
if (Get-Process vodka, game_scarlett_master -ErrorAction SilentlyContinue) { throw 'Close the game first.' }

$packs = @{ k = Join-Path $import 'pieces\own\rpf\pack\k\k.rpf'; v = Join-Path $import 'hall\own\rpf\pack\v\v.rpf' }
$listFile = Join-Path $Mods 'casino-installed.txt'  # the packs this script put there: name and hash
$ours = @(if (Test-Path $listFile) { Get-Content $listFile })
foreach ($n in $packs.Keys) {
    if (-not (Test-Path $packs[$n])) { throw "$($packs[$n]) is missing. Build it first." }
    $there = Join-Path $Mods "rpf\pack\$n\$n.rpf"
    if ((Test-Path $there) -and ("$n $((Get-FileHash $there).Hash)" -notin $ours) -and (Get-FileHash $there).Hash -ne (Get-FileHash $packs[$n]).Hash) { throw "Another mod already has a pack named '$n'. Nothing was changed." }
}

$backup = Join-Path $Mods 'casino-backup'
if (-not (Test-Path $backup)) {
    $half = "$backup.unfinished"  # only a finished copy gets the real name
    if (Test-Path $half) { Remove-Item $half -Recurse -Force -Confirm:$false }
    New-Item -ItemType Directory $half | Out-Null
    Get-ChildItem $Mods -Name | Set-Content (Join-Path $half 'mods-folder-before.txt') -Encoding utf8
    foreach ($f in 'vicerpf_mods.dll', 'Casino.asi') { if (Test-Path (Join-Path $Mods $f)) { Copy-Item (Join-Path $Mods $f) $half } }
    foreach ($d in 'rpf', 'vicerpf') { if (Test-Path (Join-Path $Mods $d)) { Copy-Item (Join-Path $Mods $d) (Join-Path $half $d) -Recurse } }
    Rename-Item $half 'casino-backup'
}
function Invoke-Rpf {
    $ErrorActionPreference = 'Continue'
    $out = & $rpf @args
    $out | Select-Object -Last 1
    if ($LASTEXITCODE) { $out; throw "vicerpf failed: $($args -join ' ')" }
}
if (-not (Test-Path (Join-Path $Mods 'vicerpf_mods.dll'))) {
    if ($Loader) { Invoke-Rpf mod loader --from $Loader --mods $Mods --layer $Layer } else { Invoke-Rpf mod loader --yes --mods $Mods --layer $Layer }
}
function Get-Installed {
    $ErrorActionPreference = 'Continue'
    $out = & $rpf mod list --mods $Mods --layer $Layer
    if ($LASTEXITCODE) { throw 'vicerpf could not list the installed mods.' }
    @($out | ForEach-Object { if ($_ -match '^\s*\d+\s+(\S+)\s') { $Matches[1] } })
}
# An early test version had another inside, 'den'. It goes first: the hall takes its place, and its pack has the same name.
if ('den' -in (Get-Installed)) { Invoke-Rpf mod uninstall $Game den --mods $Mods --layer $Layer --names $names }
# The packs first: the mount table must never name one that isn't there.
# Written down before they are copied, beside the old ones: an installation that was cut off can then simply be run again.
$new = @($packs.Keys | ForEach-Object { "$_ $((Get-FileHash $packs[$_]).Hash)" })
@($ours) + $new | Where-Object { $_ } | Select-Object -Unique | Set-Content $listFile -Encoding ascii
foreach ($n in $packs.Keys) {
    New-Item -ItemType Directory -Force (Join-Path $Mods "rpf\pack\$n") | Out-Null
    Copy-Item $packs[$n] (Join-Path $Mods "rpf\pack\$n") -Force
}
$new | Set-Content $listFile -Encoding ascii
Invoke-Rpf mod install $Game (Join-Path $import 'hall\package') --mods $Mods --layer $Layer --names $names
Invoke-Rpf mod install $Game (Join-Path $import 'pieces\package') --mods $Mods --layer $Layer --names $names
Copy-Item (Join-Path $PSScriptRoot 'build\Casino.asi') $Mods -Force
foreach ($n in $packs.Keys) { if ((Get-FileHash $packs[$n]).Hash -ne (Get-FileHash (Join-Path $Mods "rpf\pack\$n\$n.rpf")).Hash) { throw "The pack '$n' was not copied well. Run this again." } }
$have = Get-Installed
foreach ($m in 'vccasino', 'casino_props') { if ($m -notin $have) { throw "$m is not installed. Run this again." } }
if ('den' -in $have) { throw 'The old inside is still there. Run this again.' }
Write-Host "Installed in $Mods. To take it out: uninstall.ps1"
