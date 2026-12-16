# Próby na prawdziwym Windowsie (GitHub). Nie rusza żadnego dysku.
$ErrorActionPreference = 'Stop'
$exe = (Resolve-Path build\SystemRepair.exe).Path
$work = Join-Path $env:RUNNER_TEMP 'sr'
New-Item -ItemType Directory -Force "$work\src\Windows\System32", "$work\out", shots | Out-Null

$p = Start-Process $exe -ArgumentList '/report', "$work\raport.txt" -PassThru -Wait
if ($p.ExitCode) { throw "report: $($p.ExitCode)" }
$report = Get-Content "$work\raport.txt" -Raw -Encoding UTF8
$report
if ($report -notmatch 'Tryb rozruchu' -or $report -notmatch 'BCD') { throw 'raport niepełny' }

# Mały obraz WIM zamiast WinRE: sprawdza DISM (dodanie programu) i bcdedit (menu pendrive'a).
'x' | Set-Content "$work\src\Windows\System32\plik.txt"
New-WindowsImage -CapturePath "$work\src" -ImagePath "$work\test.wim" -Name test | Out-Null
$p = Start-Process $exe -ArgumentList '/mediatest', "$work\test.wim", "$work\out" -PassThru -Wait
Get-Content "$work\out\wynik.txt" -Raw -Encoding UTF8
if ($p.ExitCode) { throw 'mediatest' }
Mount-WindowsImage -ImagePath "$work\out\boot.wim" -Index 1 -Path "$work\out\mount" -ReadOnly | Out-Null
$ok = (Test-Path "$work\out\mount\Windows\System32\SystemRepair.exe") -and (Test-Path "$work\out\mount\Windows\System32\winpeshl.ini")
Dismount-WindowsImage -Path "$work\out\mount" -Discard | Out-Null
if (-not $ok) { throw 'program nie trafił do obrazu' }
$bcd = bcdedit /store "$work\out\BCD" /enum all | Out-String
$bcd
if ($bcd -notmatch 'ramdisk=\[boot\]\\sources\\boot.wim') { throw 'złe BCD' }

# Zrzut okna z danymi przykładowymi.
$env:PAKER_DEMO = '1'
$app = Start-Process $exe -PassThru
Start-Sleep 8
Add-Type -AssemblyName System.Windows.Forms, System.Drawing
$b = [System.Windows.Forms.Screen]::PrimaryScreen.Bounds
$img = New-Object System.Drawing.Bitmap $b.Width, $b.Height
[System.Drawing.Graphics]::FromImage($img).CopyFromScreen(0, 0, 0, 0, $img.Size)
$img.Save("$PWD\shots\okno.png")
Stop-Process -Id $app.Id
'Próby: OK'
