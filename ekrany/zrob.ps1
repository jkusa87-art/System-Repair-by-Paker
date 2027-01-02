param([string]$Exe, [string]$Out)
. "$PSScriptRoot\wspolne.ps1"
$env:PAKER_DEMO = '1'; $n = 0
foreach ($l in $langs) { $env:PAKER_LANG = "$n"; $n++; $d = "$Out\$l"; New-Item -ItemType Directory -Force $d | Out-Null
  $i = 0; foreach ($k in 'diag','fix','copy','drv','usb','tools') { $env:PAKER_PAGE = "$i"; $i++; Safe "$l $k" { $p = Run1 $Exe $null; Shot $p $d $k; Stop1 $p } }
  Write-Host "$l gotowe" }
exit [int]$zle
