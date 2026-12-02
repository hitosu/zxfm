# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Vasily Kazantsev
$ErrorActionPreference = 'SilentlyContinue'
"present:"
Get-PnpDevice -PresentOnly | Where-Object { $_.InstanceId -match 'VID_1209|VID_4C4A' -or $_.FriendlyName -match 'FM-1' } | ForEach-Object {
  $d = (Get-PnpDeviceProperty -InstanceId $_.InstanceId -KeyName 'DEVPKEY_Device_BusReportedDeviceDesc').Data
  '  {0,-6} {1,-15} {2,-24} bus:"{3}" {4}' -f $_.Status, $_.Class, $_.FriendlyName, $d, $_.InstanceId
}
"seen before (not present now):"
Get-PnpDevice | Where-Object { $_.Status -eq 'Unknown' -and ($_.InstanceId -match 'VID_1209|VID_4C4A') } | ForEach-Object {
  '  {0,-15} {1,-24} {2}' -f $_.Class, $_.FriendlyName, $_.InstanceId
}
