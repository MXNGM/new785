---
name: devlog
description: Post na kanał Discord devlog-785: kilka zrzutów z gry pokazujących nowości i krótki opis zmian. Używaj, gdy użytkownik napisze /devlog, oraz samodzielnie po każdym dużym kroku (skończony punkt z work.md, większa funkcja), gdy nie jest to jeszcze update/release.
---

Rola: DEV. Cel: dziennik postępów na kanale devlog (webhooki w `Tools/discord.local.json`, nigdy nie wypisuj adresów; skrypt `discord_post.ps1` sam pinguje rolę devlogu). Właściciel dał stałą zgodę na posty bez pytania i na przejęcie jego PC (computer use) na chwilę, żeby poklikać w grze.

## Kroki
1. **Co nowego:** `mds/Work/devlog_last.txt` (hash ostatniego devloga; brak pliku = ostatnie ok. 10 commitów) -> `git log <hash>..HEAD --oneline` i ostatnie wpisy `mds/Work/done.md`. Wybierz 2-4 rzeczy, które da się pokazać na obrazku.
2. **Zrzuty (3-6, PNG/WebP, każdy poniżej 10 MB, razem do 10 plików):**
   - Sceny świata/stacji bez klikania: `build\windows\bin\RelWithDebInfo\785.exe --station <nazwa> --camera at:x,y,z,yaw,pitch --screenshot plik.png --frames 150` (stację testową kopiuj tymczasowo do `Source/assets/mods/stations/`, po zrzucie usuń). Uruchamiaj z niskim priorytetem (`Start-Process ... ; $p.PriorityClass='Idle'`).
   - Menu, Nowa jazda, generator, kreator, kabina: `--menu --journey-step N --window 1920x1080 --screenshot` albo computer use (`request_access` dla okna gry; klikaj tylko w grze; po wszystkim zamknij grę).
   - Zrzuty trzymaj w `mds/Work/shots/devlog/` (poza gitem) albo w `$env:TEMP`.
   - Sprawdź każdy obrazek (Read): czy pokazuje nowość, nie jest czarny, nie zawiera niczego prywatnego.
3. **Opis (po polsku, do 1500 znaków):** nagłówek z datą, lista "dodane / zmienione / do sprawdzenia", co widać na którym zrzucie. Bez nazw plików z danymi prywatnymi, bez modeli MaSzyny w pełnej jakości.
4. **Wyślij:** `powershell -ExecutionPolicy Bypass -File Tools\discord_post.ps1 -Message $tekst -Files a.png,b.png`. Gdy odpowiedź inna niż "Wyslano (200)", napisz użytkownikowi.
5. **Zapisz:** `git rev-parse --short HEAD` do `mds/Work/devlog_last.txt`; commit tego pliku razem z innymi swoimi plikami (tylko jawne ścieżki).
6. Odpowiedz krótko: co wrzucone (liczba zrzutów, temat).

## Zasady
- Samodzielnie uruchamiaj po dużym kroku, nie przy każdej drobnostce; nie dubluj, jeśli od ostatniego devloga nie ma nowego efektu widocznego na ekranie.
- Sieć: pliki powyżej 10 MB tylko po potwierdzeniu właściciela.
- To nie release: nie tworzy tagów, nie dotyka GitHuba poza zwykłym małym commitem.

## Pozostałe kanały (ten sam plik konfiguracji)
- Po każdym nowym release: `Tools\discord_release.ps1 -Version X.Y.Z -Send` (kanał release, ping roli, link na GitHub).
- Wiadomość "strona główna" edytujesz w `Tools/discord_home.md` + `Tools\discord_home.ps1 -Send` (edycja istniejącej wiadomości). Aktualizuj przy nowej wersji.
- Kanał ogłoszeń (`announce`) jest właściciela: nigdy tam nie pisz.
