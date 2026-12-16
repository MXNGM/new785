# assets (`Source/engine/assets`): modele i import
Pliki: e3d_import (E3D MaSzyny -> `.785m`, malowania z `.mat`, `scanVehicleFolder`/`importVehicleFolder`), model785 (format `.785m` v6: punkty `smoke`, bajt `skin`), dds, gltf (cgltf), mesh_data, texture_data.
Pojazd = `assets/mods/vehicles/<nazwa>/<nazwa>.veh` + `model/` (`model.785m`, `tex/`, `skins/`, `skins.txt`, `normals/`, `sounds/`). `model/` poza gitem (licencja).
CLI: `785.exe --import-e3d <.mmd|.fiz|.e3d|folder> <vehicles>/<nazwa> [all]`, `--import-sounds`. Szczegóły: `Docs/Documentation/E3D_IMPORT_dF.md`. Plan: S3.1, S3.2.
