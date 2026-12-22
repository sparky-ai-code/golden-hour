# Opens a room while Windows Firewall blocks the game, then allows it the way the "Allow it" button does.
param([string]$Exe)
$ErrorActionPreference = 'Stop'
$Exe = (Resolve-Path $Exe).Path
$image = 'mcr.microsoft.com/windows/servercore:ltsc2022'
$failed = 0
function Check($what, $ok) { Write-Host "$(if ($ok) {'PASS'} else {'FAIL'}) $what"; if (-not $ok) { $script:failed++ } }
function Report { & $Exe --firewall-report 2>&1 | Out-Host; $p = Start-Process $Exe '--firewall-report' -PassThru -Wait; $p.ExitCode }

Set-NetFirewallProfile -All -Enabled True -DefaultInboundAction Block
docker image inspect $image *> $null; if ($LASTEXITCODE) { docker pull -q $image }
$box = docker run -d $image ping -t localhost
$gateway = (docker exec $box powershell -NoProfile -Command "(Get-NetRoute -DestinationPrefix 0.0.0.0/0 | Select-Object -First 1).NextHop").Trim()
Write-Host "second PC reaches the host at $gateway"
$probe = @'
$u = New-Object Net.Sockets.UdpClient 0; $u.EnableBroadcast = $true; $u.Client.ReceiveTimeout = 700
[byte[]]$ask = 0x47,0x48,0x4C,0x31,1,1; $from = New-Object Net.IPEndPoint ([Net.IPAddress]::Any), 0
foreach ($i in 1..8) { foreach ($to in 'GATEWAY','255.255.255.255') { [void]$u.Send($ask, 6, $to, 47010) }
  try { $r = $u.Receive([ref]$from); if ($r[4] -eq 2) { 'FOUND'; exit } } catch {} }
'NOTHING'
'@ -replace 'GATEWAY', $gateway
$encoded = [Convert]::ToBase64String([Text.Encoding]::Unicode.GetBytes($probe))
function Look { (docker exec $box powershell -NoProfile -EncodedCommand $encoded 2>$null | Select-String 'FOUND|NOTHING').ToString().Trim() }

$room = Start-Process $Exe '--headless --net-host --real-network --players 9 --secs 400 --code-file code.txt' -PassThru
Start-Sleep 5
try {
    Get-NetFirewallApplicationFilter | Where-Object Program -eq $Exe | Get-NetFirewallRule | Remove-NetFirewallRule
    Check 'an exe Windows has no rule for counts as blocked' ((Report) -eq 1)
    Check 'its room is invisible to a second PC' ((Look) -eq 'NOTHING')
    foreach ($p in 'UDP', 'TCP') { New-NetFirewallRule -DisplayName 'goldenhour.exe' -Program $Exe -Direction Inbound -Action Block -Protocol $p | Out-Null }
    New-NetFirewallRule -DisplayName 'goldenhour.exe' -Program 'C:\other\goldenhour.exe' -Direction Inbound -Action Block -Protocol UDP | Out-Null
    Check 'a dismissed Windows prompt counts as blocked' ((Report) -eq 1)
    Check 'its room is invisible to a second PC' ((Look) -eq 'NOTHING')
    foreach ($i in 1, 2) { $p = Start-Process $Exe '--allow-network' -PassThru -Wait; Check "allowing works, time $i" ($p.ExitCode -eq 0) }
    Check 'the game now counts as allowed' ((Report) -eq 0)
    Check 'a second PC finds the room' ((Look) -eq 'FOUND')
    Check 'allowing twice adds one rule' (@(Get-NetFirewallRule -DisplayName 'Golden Hour (play on your network)').Count -eq 1)
    Check 'a different program with the same rule name stays blocked' (@(Get-NetFirewallApplicationFilter | Where-Object Program -eq 'C:\other\goldenhour.exe' | Get-NetFirewallRule | Where-Object { $_.Enabled -eq 'True' -and $_.Action -eq 'Block' }).Count -eq 1)
} finally { Stop-Process $room -ErrorAction SilentlyContinue; docker rm -f $box | Out-Null }
exit $failed
