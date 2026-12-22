# System Repair by Paker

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

## Pilotaż asystenta Paker (gałąź testowa)
- Lokalny doradca tekstowy pokazuje rzeczywiste wyniki ostatniej diagnozy, liczy poziomy i porządkuje istniejące ostrzeżenia oraz błędy. Maksymalnie 30 wpisów, pełna lista w głównym oknie. Dane demonstracyjne są oznaczone.
- Nie może sam uruchomić skanu, wykonywać napraw, zapisywać raportu, uruchamiać poleceń, wysyłać danych ani resetować komputera. To reguły, nie model generatywny. Nie dodano mowy ani komunikacji z innymi aplikacjami. WinRE pozostaje bez dodatkowych zależności.
- Nowe teksty w 14 językach, aktualne natywne kolory systemu; przełącznik motywów i ręczny wybór języka wymagają osobnego etapu. Nie zmieniono wersji ani instalatora.

### Paker Connect – prototyp odbiornika
Osobny, nieinstalowany odbiornik testowy rozpoznaje wyłącznie kanoniczny JSON v1 trasy Cleaner → System Repair, pojedynczą zaobserwowaną obserwację i aktualny czas (mniej niż 120 s). Odrzuca nieznane pola, ścieżki, komendy, duplikaty, inny format i starą obserwację. Żadna naprawa, skan, zapis lub akcja nie jest wykonywana. Potwierdzenie oznacza odbiór struktury, nie wyświetlenie w GUI, nie tożsamość procesu i nie wynik diagnozy. Kod nie jest linkowany do produkcyjnego EXE i nie uruchamia się w WinRE. Zaufany host i zgoda natywna będą konieczne przed podłączeniem do aplikacji.
