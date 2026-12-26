# kabina i dźwięk pojazdu (`Source/game/src`)
loco_sound (format `sounds.txt`: `ctl/ctlpos` = `kCtl*`), ambient_sound (`pack/*/ambient/ambient.txt`, las >= 40 drzew w 60 m), `App::drawCabPanel` (F3), `App::animateCabControls` (płynny ruch kontrolek), kabina z `.785m` (kamera `C`, `driver1sitpos`, `m_cabHeading`), światła L (`SetLightsCommand`, `addSpotLight`), dym `App::m_smoke` (600 kłębów, bez w kabinie).
Dźwięk tylko z własnego `.mmd`. Plan: kabina z danych (S3.2), dźwięk (S6).
Kontrolki generyczne (S3.6, v7 `.785m`): `kCtlGeneric`..+63, tablica `Model785::cabControls`, stan `TrainVehicle::cabExtra`, komenda `CabControlCommand`; format w `Documentation/formats/785m.md`. Urządzenia i reguły rozruchu w danych: jeszcze nie.
