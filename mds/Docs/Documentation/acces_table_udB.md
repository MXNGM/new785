# Tabela flag (dostęp i styl)

Flaga = litery po `_` na końcu nazwy pliku lub folderu, przed rozszerzeniem. Mała = odczyt, wielka = odczyt+edycja. Manager (PLAN) ma r+w do wszystkiego, bez względu na flagi. Folder z flagą: obowiązuje pliki w środku, chyba że mają własne. Brak flagi w Work/Plan/Marketing: jak flaga folderu (Work=DF, Plan=F, Marketing=MF, Models=OF).

| Flaga | Odbiorca | Edycja | Odczyt |
|:--|:--|:--|:--|
| d / D | Developer | D | d, D |
| m / M | Marketing | M | m, M |
| o / O | Modelarz (MODEL) | O | o, O |
| c / C | dowolny Claude | C | c, C |
| u / U | Użytkownik | U | u, U |
| a | każdy (tylko odczyt) | nikt (Manager) | a |

Styl pisania (priorytet rośnie): Normal 0 (bez F/B), DEV 1 (flagi d/D), **F** = DEV_VC 2, **B** = Beautiful 3. Wytyczne: `Writing_Instructions/<Styl>/ins_a.md`. Gdy kilka stylów: wygrywa wyższy priorytet. TokenCompress: Work, Plan, Marketing, plus każdy plik z F.

Przykłady: `test_dcu.md` = czytają dev, Claude, użytkownik. `cos_DFu.md` = styl DEV_VC, dev edytuje, użytkownik czyta. `test_cdM.md` = edytuje marketing, czytają dev i Claude.
