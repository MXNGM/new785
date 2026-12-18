# import-panel (`Source/game/src/import_panel.*`)
Zakładki: MaSzyna (folder główny -> `dynamic\pkp`, pola wyboru, EZT/elektrowozy/6Dg na czerwono), Cały folder, Jeden model, Malowania. Opcja Styl PS1 działa w C++ (`engine/assets/src/ps1.cpp`: decymacja QEM siatek + zmniejszanie tekstur z paletą, równolegle na wszystkich rdzeniach), bez Pythona. `Tools/ps2_vehicle` zostaje jako referencja. Headless: `TE_PS1=<0..2> 785.exe --import-e3d <folder> <cel>`.
Lokomotywownia: `--depot [pojazd@malowanie]`, `App::startDepot`, `DemoSim::setViewOnly`.
