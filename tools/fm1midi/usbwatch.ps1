# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Vasily Kazantsev
param([int]$Seconds = 180)
$end = (Get-Date).AddSeconds($Seconds); $last = 'x'
while ((Get-Date) -lt $end) {
  $d = Get-PnpDevice -PresentOnly -ErrorAction SilentlyContinue |
    Where-Object { $_.InstanceId -match '^USB\\VID_(1209|4C4A)&PID_[0-9A-F]{4}\\' -or $_.FriendlyName -match 'UBOOT|WL82' } |
    ForEach-Object { $_.InstanceId + ' [' + $_.FriendlyName + ']' } | Sort-Object
  $s = ($d -join ' | ')
  if ($s -ne $last) {
    $t = Get-Date -Format 'HH:mm:ss'
    if ($s) { Write-Output ($t + '  ' + $s) } else { Write-Output ($t + '  (no FM-1 on USB)') }
    $last = $s
  }
  Start-Sleep -Milliseconds 700
}
