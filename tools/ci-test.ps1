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

# Naprawy na wirtualnym dysku: układ GPT z partycją EFI i "drugim Windows".
$vhd = "$work\t.vhdx"
@"
create vdisk file="$vhd" maximum=1500 type=expandable
attach vdisk
convert gpt
create partition efi size=100
format fs=fat32 quick label=ESP
create partition primary
format fs=ntfs quick label=WIN
assign letter=V
exit
"@ | Set-Content "$work\dp.txt" -Encoding ASCII
diskpart /s "$work\dp.txt" | Out-Host
try {
  New-Item -ItemType Directory -Force V:\Windows\System32\config, V:\Windows\SoftwareDistribution, V:\Windows\System32\catroot2 | Out-Null
  Copy-Item C:\Windows\Boot V:\Windows\Boot -Recurse
  Copy-Item C:\Windows\System32\config\BCD-Template V:\Windows\System32\config\
  'x' | Set-Content V:\Windows\System32\config\SYSTEM
  # bcdboot potrzebuje jeszcze opisów wpisów i plików z System32
  Copy-Item C:\Windows\System32\Boot V:\Windows\System32\Boot -Recurse
  Copy-Item C:\Windows\System32\bootstr.dll V:\Windows\System32\
  New-Item -ItemType Directory -Force V:\Windows\System32\en-US | Out-Null
  Copy-Item C:\Windows\System32\en-US\bootstr.dll.mui V:\Windows\System32\en-US\
  foreach ($f in 'winload.efi', 'ntoskrnl.exe') { Copy-Item "C:\Windows\System32\$f" V:\Windows\System32\ }
  $esp = Get-Partition -DriveLetter V | ForEach-Object { Get-Partition -DiskNumber $_.DiskNumber } | Where-Object GptType -eq '{c12a7328-f81f-11d2-ba4b-00a0c93ec93b}'
  $espPath = $esp.AccessPaths | Where-Object { $_ -like '\\?\Volume*' } | Select-Object -First 1
  if (-not $espPath) { throw 'brak ścieżki ESP' }

  function Repair($action) {
    $p = Start-Process $exe -ArgumentList '/repair', $action, 'V:', "$work\$action.txt" -PassThru -Wait
    Get-Content "$work\$action.txt" -Raw -Encoding UTF8 | Out-Host
    if ($p.ExitCode) { throw "naprawa $action" }
  }
  Repair 'boot'
  if (-not (Test-Path -LiteralPath "${espPath}EFI\Microsoft\Boot\bootmgfw.efi")) { throw 'brak bootmgfw na ESP' }
  if (-not (Test-Path -LiteralPath "${espPath}EFI\Microsoft\Boot\BCD")) { throw 'brak BCD na ESP' }
  # drugi raz: istniejący BCD musi dostać kopię
  Repair 'boot'
  if ((Get-Content "$work\boot.txt" -Raw -Encoding UTF8) -notmatch 'Kopia starego BCD') { throw 'brak kopii BCD' }
  # uszkodzony BCD ma powstać od nowa
  [IO.File]::WriteAllText("${espPath}EFI\Microsoft\Boot\BCD", 'śmieci')
  Repair 'boot'
  if ((Get-Content "$work\boot.txt" -Raw -Encoding UTF8) -notmatch 'od nowa') { throw 'uszkodzony BCD niewykryty' }
  bcdedit /store "${espPath}EFI\Microsoft\Boot\BCD" /enum all | Out-Host
  if ($LASTEXITCODE) { throw 'BCD po naprawie nieczytelne' }
  Repair 'wu'
  if (Test-Path V:\Windows\SoftwareDistribution) { throw 'SoftwareDistribution nie odsunięty' }
  Repair 'chkdsk'

  # Uszkodzony profil: klucz SID (tymczasowy) i SID.bak (właściwy).
  $sid = 'S-1-5-21-1-2-3-1001'
  $pl = 'HKLM\SOFTWARE\PakerTmp\Microsoft\Windows NT\CurrentVersion\ProfileList'
  reg add "$pl\$sid" /v ProfileImagePath /d 'C:\Users\TEMP' /f | Out-Null
  reg add "$pl\$sid.bak" /v ProfileImagePath /d 'C:\Users\jan' /f | Out-Null
  reg save HKLM\SOFTWARE\PakerTmp V:\Windows\System32\config\SOFTWARE /y | Out-Null
  reg delete HKLM\SOFTWARE\PakerTmp /f | Out-Null
  New-Item -ItemType Directory -Force V:\Users\jan\Documents, V:\Users\jan\AppData\Local, V:\Users\Public | Out-Null
  'wazny plik' | Set-Content V:\Users\jan\Documents\praca.txt
  'x' | Set-Content V:\Users\jan\AppData\Local\cache.bin
  Repair 'profile'
  reg load HKLM\PakerCheck V:\Windows\System32\config\SOFTWARE | Out-Null
  $q = reg query 'HKLM\PakerCheck\Microsoft\Windows NT\CurrentVersion\ProfileList' /s | Out-String
  reg unload HKLM\PakerCheck | Out-Null
  $q
  if ($q -notmatch "ProfileList\\$sid\r?\n\s+ProfileImagePath\s+REG_SZ\s+C:\\Users\\jan") { throw 'profil nie przywrócony' }

  $p = Start-Process $exe -ArgumentList '/backup', 'V:', 'jan', 'C:', "$work\kopia.txt" -PassThru -Wait
  Get-Content "$work\kopia.txt" -Raw -Encoding UTF8
  if ($p.ExitCode) { throw 'kopia' }
  $copy = Get-ChildItem C:\KopiaPaker -Directory | Select-Object -First 1
  if ((Get-Content "$($copy.FullName)\Documents\praca.txt") -ne 'wazny plik') { throw 'brak pliku w kopii' }
  if (Test-Path "$($copy.FullName)\AppData") { throw 'AppData nie powinno być kopiowane' }
} finally {
  "select vdisk file=`"$vhd`"`ndetach vdisk" | Set-Content "$work\dp2.txt" -Encoding ASCII
  diskpart /s "$work\dp2.txt" | Out-Null
}

$p = Start-Process $exe -ArgumentList '/drivers', 'C:', "$work\sterowniki.txt" -PassThru -Wait
Get-Content "$work\sterowniki.txt" -Raw -Encoding UTF8
if ($p.ExitCode) { throw 'lista sterowników' }

# Zrzuty okna z danymi przykładowymi: każda strona, jasny i ciemny tryb, ustawienia, inny język.
$env:PAKER_DEMO = '1'
Add-Type -AssemblyName System.Windows.Forms, System.Drawing
$prefs = 'HKCU:\Software\Paker\SystemRepair'
New-Item $prefs -Force | Out-Null
$views = @(@(0,2,1,''), @(1,2,1,''), @(1,1,3,''), @(2,1,1,''), @(3,2,1,''), @(4,1,1,''), @(5,2,2,''), @(0,2,1,'1'), @(0,1,12,'1'))
foreach ($v in $views) {
  $env:PAKER_PAGE = $v[0]; $env:PAKER_SETTINGS = $v[3]
  Set-ItemProperty $prefs Theme $v[1] -Type DWord; Set-ItemProperty $prefs Language $v[2] -Type DWord
  $a = Start-Process $exe -PassThru
  Start-Sleep 5
  if ($a.HasExited) { throw "program zakończył się na stronie $($v[0])" }
  $bb = [System.Windows.Forms.Screen]::PrimaryScreen.Bounds
  $im = New-Object System.Drawing.Bitmap $bb.Width, $bb.Height
  [System.Drawing.Graphics]::FromImage($im).CopyFromScreen(0, 0, 0, 0, $im.Size)
  $im.Save("$PWD\shots\strona-$($v -join '-').png")
  Stop-Process -Id $a.Id; Start-Sleep 1
}
Remove-Item Env:PAKER_PAGE, Env:PAKER_SETTINGS -ErrorAction SilentlyContinue
Remove-Item $prefs -Recurse -Force
$app = Start-Process $exe -PassThru
Start-Sleep 8
$b = [System.Windows.Forms.Screen]::PrimaryScreen.Bounds
$img = New-Object System.Drawing.Bitmap $b.Width, $b.Height
[System.Drawing.Graphics]::FromImage($img).CopyFromScreen(0, 0, 0, 0, $img.Size)
$img.Save("$PWD\shots\okno.png")
# Aktualizacja nie może wymusić zakończenia działającej naprawy.
$setup = (Resolve-Path build\SystemRepair-Setup.exe).Path
$blocked = Start-Process $setup -ArgumentList '/S' -Wait -PassThru
if ($blocked.ExitCode -ne 2 -or !(Get-Process -Id $app.Id -ErrorAction SilentlyContinue)) { throw 'instalator nie ochronił działającego procesu' }
Stop-Process -Id $app.Id
Remove-Item Env:PAKER_DEMO
$p = Start-Process $setup -ArgumentList '/S' -Wait -PassThru
if ($p.ExitCode) { throw "instalacja: $($p.ExitCode)" }
$reg = Get-ItemProperty 'HKLM:\SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\PakerSystemRepair'
if ($reg.DisplayVersion -ne (Get-Item $exe).VersionInfo.ProductVersion) { throw 'niepoprawna wersja instalatora w rejestrze' }
$dir = $reg.InstallLocation
if (!(Test-Path "$dir\SystemRepair.exe")) { throw 'brak zainstalowanego EXE' }
& "$PSScriptRoot\wznowienie.ps1" -Setup $setup -Exe "$dir\SystemRepair.exe"
'ważne dane' | Set-Content "$dir\plik-uzytkownika.txt"
$un = Start-Process "$dir\Odinstaluj.exe" -ArgumentList '/S' -Wait -PassThru
if ($un.ExitCode) { throw "deinstalacja: $($un.ExitCode)" }
if (!(Test-Path "$dir\plik-uzytkownika.txt")) { throw 'deinstalator usunął pliki użytkownika' }
Remove-Item "$dir\plik-uzytkownika.txt"
Remove-Item "$dir" -ErrorAction SilentlyContinue
'Próby: OK'
