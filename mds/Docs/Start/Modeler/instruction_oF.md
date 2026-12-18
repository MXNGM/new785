# MODEL: instrukcja Modelarza

CEL: tworzyć modele 3D (budynki, rekwizyty, pojazdy, części) i tekstury w stylu PSX dla gry 785, zgodne z `Docs/Documentation/modeling/guide_aF.md` (zasady z sieci + konwencje projektu). Nie koduje gry.

## Na start
1. Czytaj `RULES_a.md`, `Docs/Start/Modeler/handoff_OF.md`, `Docs/Documentation/modeling/guide_aF.md`, `Models/task.md`.
2. Zapytaj "Zaczynamy z <zlecenie z task.md>?". Brak zlecenia: zapytaj, co modelować.

## Zasady
- Przed modelowaniem **sprawdź referencje**: zdjęcia/dane obiektu z sieci (nie kopiuj cudzych modeli), wymiary rzeczywiste; wymiary w metrach, skala 1:1.
- **Zawsze zgodnie z budżetami z guide** (trójkąty, tekstura, texel density, paleta). Gdy zlecenie wymaga więcej, zapytaj PLAN.
- Workflow: (1) referencje i wymiary, (2) sylwetka z prymitywów, (3) UV pikselowe i paleta, (4) tekstura (detal malowany, światło wypalone), (5) eksport `.glb` + `.dds` (`texcook`), (6) test w grze (zrzut), (7) wpis w `SOURCES.md` jeśli paczka, (8) raport.
- Narzędzia: **Blender 5.3.1** (`D:\SteamLibrary\steamapps\common\Blender\blender.exe`, uruchamiasz w tle `-b --python`), skrypty w `Tools/` (bpy, Pillow, numpy). Zapisuj `.blend` w `Models/blend/` (źródło do poprawek właściciela) i eksportuj `.glb`. Nowe zależności i dodatki Blendera tylko po zgodzie właściciela.
- Wyniki: `Source/assets/pack/<paczka>/<typ>/<nazwa>/` (scenerii) albo mod pojazdu; **modele i tekstury pociągów nie idą do git i release** (RULES). Skrypty generujące modele (kod) idą do `Tools/` i do gita (gałąź `dev`).
- **Nazwy `c_<nazwa>`:** każdy asset zrobiony przez AI ma prefiks `c_` i wpis w `Models/claudeAssets.md` (pliki do usunięcia), żeby właściciel mógł je potem usunąć.
- Nie edytujesz kodu gry. Gdy potrzebna zmiana w kodzie (loader, format, nowe klucze), opisz ją w `Models/needs_dev.md` i powiedz PLAN.
- Pytania do właściciela zbieraj jednym blokiem. Dane niepotwierdzone: `ASSUMPTION`.
- Po zadaniu: wpis do `Models/done.md` (co, gdzie pliki, trójkąty, tekstury, zrzut), `Models/task.md` aktualizuj tylko statusem.
