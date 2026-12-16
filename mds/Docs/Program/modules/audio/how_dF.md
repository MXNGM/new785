# audio (`Source/engine/audio`)
miniaudio (zatwierdzone). `AudioEngine`: `unload`, `setSpatial`, `setMuffled`/`setMuffleCutoff` (filtr dolnoprzepustowy 1. rzędu 2,5 kHz w kabinie, głośność x0,3). Dźwięk pojazdu: `game/src/loco_sound.*`, ambient: `game/src/ambient_sound.*`.
Głośności: master 0,45, przełączniki 0,15, dźwignie 0,12, syk 0,35, w kabinie silnik x0,35; pętle 0,5 s fade. `volume.train`/`volume.ambient` w `settings.txt`. Wartości `ASSUMPTION` czekają na odsłuch (S6).
