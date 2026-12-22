# System Repair by Paker

[English](README.en.md)

Diagnoza i naprawa rozruchu, aktualizacji i kont w Windows. Jeden plik `SystemRepair.exe`, który działa w zwykłym Windows i z pendrive'a ratunkowego.

## Wersja 0.3
- naprawa uszkodzonego profilu (z kopią rejestru), kopia plików użytkownika, usuwanie dodanych sterowników,
- naprawy po potwierdzeniu: rozruch (z kopią BCD), SFC, DISM, Windows Update, cofanie aktualizacji, chkdsk,
- diagnoza tylko odczytuje: rozruch, BCD, stan aktualizacji,
- raport tekstowy (`SystemRepair.exe /report raport.txt` bez okna),
- pendrive ratunkowy UEFI z WinRE komputera (kasuje pendrive; tylko dyski USB bez Windows).

## Budowanie
`./build.sh` (g++ i mingw-w64).

## Wersja 0.3.4 – bezpieczeństwo
- Tworzenie nośnika wymaga rozpoznanego modelu, numeru seryjnego i układu partycji. Nośniki z partycją EFI/aktywną lub niedostępnym woluminem są pomijane. Odłącz pozostałe dyski USB przed operacją; nie odłączaj wybranego nośnika do zakończenia. Kontrole tożsamości przed i po formatowaniu nie są atomową blokadą DiskPart.
- BCD naprawiany jest tylko na jednoznacznej partycji rozruchowej tego samego dysku. Układy z rozruchem na innym dysku wymagają ręcznej naprawy.
- Kopia plików wymaga innego fizycznego (lub wirtualnego) dysku; katalogi źródłowe i docelowe nie mogą być przekierowaniami.
- Wbudowane testy CI wykonują naprawy na obrazie WIM i dysku wirtualnym, nie na rzeczywistym pendrivie.

## Wersja 0.3.5 – aktualizacje
Instalator i deinstalator odmawiają działania, jeżeli proces System Repair jest uruchomiony. Zakończ naprawę i zamknij program, a następnie ponów aktualizację. Nie jest wymuszane zakończenie procesu. Deinstalacja usuwa tylko pliki instalatora.
