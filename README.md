# System Repair by Paker

Diagnoza i (w kolejnych wersjach) naprawa rozruchu, aktualizacji i kont w Windows. Jeden plik `SystemRepair.exe`, który działa w zwykłym Windows i z pendrive'a ratunkowego.

## Wersja 0.3
- naprawa uszkodzonego profilu (z kopią rejestru), kopia plików użytkownika, usuwanie dodanych sterowników,
- naprawy po potwierdzeniu: rozruch (z kopią BCD), SFC, DISM, Windows Update, cofanie aktualizacji, chkdsk,
- diagnoza tylko odczytuje: rozruch, BCD, stan aktualizacji,
- raport tekstowy (`SystemRepair.exe /report raport.txt` bez okna),
- pendrive ratunkowy UEFI z WinRE komputera (kasuje pendrive; tylko dyski USB bez Windows).

## Budowanie
`./build.sh` (g++ i mingw-w64).
