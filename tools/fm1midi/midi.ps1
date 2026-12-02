# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Vasily Kazantsev
# midi.ps1: fmmidi.cs's front (README.md).
param([switch]$List, [string]$Port = "FM-1", [string]$Send = "", [int]$Gap = 100, [int]$Listen = 1500,
      [switch]$Ident, [string]$Blind = "", [string]$Serve = "", [string]$Step1 = "", [switch]$SelfTest,
      [switch]$ZxState, [switch]$ZxTest, [string]$ZxReport = "",
      [string]$ZxType = "", [switch]$ZxReset, [switch]$ZxAuto, [string]$ZxUpload = "", [string]$Kind = "tap", [switch]$Only,
      [string]$ZxShot = "", [string]$ZxMachine = "", [string]$ZxLcd = "", [switch]$ZxGlo,
      [string]$ZxButton = "", [int]$Hold = 0, [string]$ZxKnob = "", [int]$Clicks = 1, [int]$ZxNote = -1, [string]$ZxSave = "",
      [switch]$ZxFiles, [int]$ZxDelete = -1, [string]$ZxRecord = "", [int]$Seconds = 5, [int]$ZxGet = -1,
      [string]$Out = "", [switch]$ZxLayout)
$ErrorActionPreference = 'Stop'
if ([IntPtr]::Size -ne 8) { throw "64-bit PowerShell needed" }
Add-Type -TypeDefinition (Get-Content -Raw (Join-Path $PSScriptRoot 'fmmidi.cs'))
if ($List) { [FmMidi]::List(); exit 0 }
if ($SelfTest) { exit [FmMidi]::SelfTest((Join-Path $PSScriptRoot 'ptfm.fwsc'), (Join-Path $PSScriptRoot 'frames.txt'), (Join-Path $PSScriptRoot 'reqs.txt')) }
if ($ZxType) { exit [FmMidi]::ZxSimple($Port, 0x10, $ZxType) }
if ($ZxReset) { exit [FmMidi]::ZxSimple($Port, 0x12, $null) }
if ($ZxAuto) { exit [FmMidi]::ZxSimple($Port, 0x13, $null) }
if ($ZxUpload) { exit [FmMidi]::ZxUpload($Port, $ZxUpload, $(if ($Kind -eq 'snap') { 2 } elseif ($Kind -eq 'disk') { 4 } elseif ($Kind -eq 'map') { 5 } elseif ($Kind -eq 'rom') { 7 } else { 1 }) + $(if ($Only) { 64 } else { 0 })) }   # (-Kind tap|snap|disk|map|rom; -Only: into the library only, the kind's bit 6)
if ($ZxShot) { exit [FmMidi]::ZxShot($Port, $ZxShot) }
if ($ZxButton) { exit [FmMidi]::ZxButton($Port, $ZxButton, $Hold) }
if ($ZxSave) { exit [FmMidi]::ZxSave($Port, $ZxSave) }
if ($ZxNote -ge 0) { exit [FmMidi]::ZxNote($Port, $ZxNote, $Hold) }
if ($ZxKnob) { exit [FmMidi]::ZxKnob($Port, $ZxKnob, $Clicks) }
if ($ZxGlo) { exit [FmMidi]::ZxSimple($Port, 0x15, $null) }
if ($ZxLcd) { exit [FmMidi]::ZxLcd($Port, $ZxLcd) }
if ($ZxMachine) { exit [FmMidi]::ZxSimple($Port, 0x14, $ZxMachine) }   # (48, 128, +2, pentagon)
if ($ZxState) { exit [FmMidi]::ZxStatus($Port, 1) }
if ($ZxFiles) { exit [FmMidi]::ZxFiles($Port) }
if ($ZxRecord) { exit [FmMidi]::ZxRecord($Port, $ZxRecord, $Seconds) }
if ($ZxLayout) { exit [FmMidi]::ZxLayout($Port) }   # (the library's blocks: which file each is in)
if ($ZxGet -ge 0) { exit [FmMidi]::ZxGet($Port, $ZxGet, $Out) }   # (the library's file N to the PC: -Out FILE, else its name here)
if ($ZxDelete -ge 0) { exit [FmMidi]::ZxDelete($Port, $ZxDelete) }
if ($ZxTest) { exit [FmMidi]::ZxStatus($Port, 2) }
if ($ZxReport) { exit [FmMidi]::ZxReport($Port, $ZxReport) }
if ($Ident) { exit [FmMidi]::Ident($Port) }
if ($Blind) { exit [FmMidi]::Blind($Port, $Blind, $Gap) }
if ($Step1) { exit [FmMidi]::Step1($Port, $Step1) }
if ($Serve) { exit [FmMidi]::Serve($Port, $Serve) }
$sends = @()
if ($Send) { $sends = $Send.Split('|') }
exit [FmMidi]::Run($Port, $sends, $Gap, $Listen)
