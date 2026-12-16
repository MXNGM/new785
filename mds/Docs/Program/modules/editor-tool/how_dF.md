# editor (`Source/game/src/track_editor.*`, `Source/editor/main.cpp`)
`785editor.exe` = osobny program na bibliotece `game785_common` (cały game/src poza main). Pasek 16 narzędzi (`kEditorTools` w `app.cpp`): 1 Tor, 2 Rozjazd, 3 Usuń, 4 Profil, 5 Peron, 6 Równoległy, 7 Zaznacz, 8 Numery, 9 Uchwyty, 0 Detale, - Zieleń, = Płoty, \ Miarka, ' Budynki, ; Złącza, / Malowanie. F2 widok 2D, Ctrl+Z/Y undo całej sceny (`DemoSim::Snapshot`), R odwróć, G precyzyjnie.
Panel narzędzia po prawej (`drawToolPanel`), pasek u góry (`drawEditorToolbar`). Zapis: `Save station (.stn)`.
Plan: S4.1 (po md właściciela), S4.2 wysokości.
