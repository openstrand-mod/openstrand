# Run once, elevated (firewall_block.py install shows the UAC prompt).
# Second, independent layer under the proxy's network policy (redirect/network_policy.h): Windows Firewall blocks every
# OUTBOUND connection of each Death Stranding test copy (<Copies>\s<N>\ds.exe) except loopback and the
# listed co-op peers, so a modded copy cannot reach the game's online service even if a hook is missed.
# Nothing for the real Steam install or any other program. Idempotent: an existing rule with the same name and the same
# remote addresses is kept; a rule whose addresses differ (peers changed) is replaced.
# The fixture <Copies>\fwtest\ds.exe gets the same rule so the block can be proven without the game.
# Remove everything again with:  Get-NetFirewallRule -DisplayName 'openstrand-dskit death-stranding *' | Remove-NetFirewallRule
param([string]$Copies, [int[]]$Slots = (0..15), [string[]]$Peers = @())
if (-not $Copies) { throw 'pass -Copies <the Windows folder that holds s0, s1, s2 (dsconfig copies)>' }
$Copies = $Copies.TrimEnd('\')

function ToNum([string]$ip) { $b = ([System.Net.IPAddress]::Parse($ip)).GetAddressBytes(); return ([uint64]$b[0] -shl 24) + ([uint64]$b[1] -shl 16) + ([uint64]$b[2] -shl 8) + [uint64]$b[3] }
function ToIp([uint64]$n) { return '{0}.{1}.{2}.{3}' -f (($n -shr 24) -band 255), (($n -shr 16) -band 255), (($n -shr 8) -band 255), ($n -band 255) }

# Allowed IPv4 holes: 127.0.0.0/8 plus each peer. Blocked = the complement, as ranges.
$holes = @(@{ lo = [uint64](ToNum '127.0.0.0'); hi = [uint64](ToNum '127.255.255.255') })
foreach ($p in $Peers) { $n = ToNum $p; $holes += @{ lo = $n; hi = $n } }
$holes = $holes | Sort-Object { $_.lo }
$ranges = @(); $next = [uint64]0
foreach ($h in $holes) {
  if ($h.lo -gt $next) { $ranges += ('{0}-{1}' -f (ToIp $next), (ToIp ($h.lo - 1))) }
  if ($h.hi + 1 -gt $next) { $next = $h.hi + 1 }
}
if ($next -le [uint64]4294967295) { $ranges += ('{0}-255.255.255.255' -f (ToIp $next)) }
$ranges += '::2-ffff:ffff:ffff:ffff:ffff:ffff:ffff:ffff'   # all IPv6 but :: and ::1

$targets = @(); foreach ($s in $Slots) { $targets += @{ name = "openstrand-dskit death-stranding s$s outbound block"; exe = "$Copies\s$s\ds.exe" } }
$targets += @{ name = 'openstrand-dskit death-stranding fwtest outbound block'; exe = "$Copies\fwtest\ds.exe" }
$created = 0; $kept = 0; $replaced = 0
foreach ($t in $targets) {
  $old = Get-NetFirewallRule -DisplayName $t.name -ErrorAction SilentlyContinue
  if ($old) {
    $have = (($old | Get-NetFirewallAddressFilter).RemoteAddress) -join ','
    if ($have -eq ($ranges -join ',')) { $kept++; continue }
    $old | Remove-NetFirewallRule; $replaced++
  }
  New-NetFirewallRule -DisplayName $t.name -Direction Outbound -Action Block -Program $t.exe -Protocol Any `
    -RemoteAddress $ranges -Profile Any | Out-Null
  $created++
}
"openstrand-dskit death-stranding outbound block: $created created ($replaced replaced), $kept kept; blocked ranges: $($ranges -join ' ')"
