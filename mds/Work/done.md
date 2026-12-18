# done.md

## 2026-12-18 Szybszy import E3D (S3.1 pkt 4)
Kompresja PS1 przeniesiona z Pythona do C++ (`ps1.cpp`): decymacja QEM + wygładzone normalne, tekstury (mip źródła, Lanczos, paleta 256, alfa 4 bity), wszystko równolegle (części modelu, tekstury, warianty, malowania, dźwięki). Bez nowych bibliotek.

Czasy (cały folder z `I:\MaSZyna`, RelWithDebInfo, 12 rdzeni):

| Pojazd | Przed (Python + import) | Po (C++) |
|---|---|---|
| SM42 (9 modeli, 44 malowania) | 28 s + 16 s = 44 s | 5,4 s |
| ST44 (3 modele, 19 malowań) | 31 s + 4,8 s = 36 s | 7,7 s |
| 430wa_v2 (EZT) | 43,5 s + 0,8 s = 44 s | 2,7 s |
| EP07 | 85 s Python (odrzucony: elektrowóz) | nie dotyczy |

Wynik: SM42 model.785m 1,82 MB (Python 1,88 MB), tex 38 MB i skins 59 MB (bez różnicy), PSNR tekstur względem wersji Pythona zwykle > 30 dB (różnice z palety).
Panel: Styl PS1 woła C++ bezpośrednio. Do sprawdzenia przez użytkownika: wygląd w grze (SM42, ST44) i import z panelu.
