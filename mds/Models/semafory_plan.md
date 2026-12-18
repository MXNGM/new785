# Plan: modułowy zestaw sygnałów PKP (MODEL, 2026-12-18)

Źródła: transportszynowy.pl (budowa sygnalizatorów, Ie-117), bsk.isdr.pl (rodzaje sygnałów), nazwy i wymiary modeli MaSzyny (`models/sem`, tylko odczyt), zdjęcie od właściciela. Niepotwierdzone: `ASSUMPTION`.

## Wnioski z badań
- Sygnalizator = głowica (komory 1-6) na słupie (semafor wysoki) albo na podstawie (karzełek), fundament betonowy lub stalowy. Głowicę mocuje się **śrubami do słupa** (zaciski, wizjer do ustawienia), może wisieć **z boku słupa** (lewa/prawa) lub na szczycie, czasem na wysięgniku (H, przy trakcji).
- Tarcza tła (blacha tła) głowicy jest **czarna, w kształcie kapsuły** (szerokość 595 mm, końce półkoliste; wysokość 0,35 m na komorę + 0,28 m; wg pomiaru MaSzyny), soczewka 205 mm, rozstaw 350 mm, daszki 550 mm (karzełek 300 mm). Pod głowicą skrzynka zbiorcza z przewodami.
- Słupy (Ie-117): M1 semafor półsamoczynny: pasy 500 mm (czerwono-białe), M2 samoczynny: biały, M3 powtarzacz/Sz/tarcza ostrzegawcza/zaporowa/manewrowa: szary, M4 tarcza ostrzegawcza przejazdowa: pasy czarno-białe 500 mm. Wysokości: GI 4,8, GII 5,1, GIII 5,8, GIV 6,2, GV 6,7 m. Średnica słupa: nie podana (ASSUMPTION 190 mm, wg zdjęcia grubszy niż rura 112 mm z MaSzyny).
- Drabinka inspekcyjna z koszem, tabliczka opisowa, wskaźniki W, pas świetlny (zielony/pomarańczowy pod dolną lampą), wysięgnik, uszynienie.
- Układ lamp od góry (z nazw MaSzyny): wjazdowy 5 komór `z p c p b`; 4 komory `z c p b`, `p c p b`, `z c z b`; 3 komory `z c b`, `p c b`, `z c p`; 2 komory `z c`, `p c`, `c b`. Karzełki `ks2..ks6`.

## Moduły (zamiast ok. 300 modeli, ok. 20)
| Moduł | Ile | Uwagi |
|:--|:--|:--|
| `c_sig_head_1` ... `_6` | 6 | głowica wysoka: kapsuła, komory, kołnierze, daszki 550, zaciski i skrzynka; sloty na soczewki jako węzły `slot_1..n` |
| `c_sig_dhead_2` ... `_6` | 5 | głowica karzełkowa (wąska, daszki 300) |
| `c_sig_lens` | 1 | soczewki jako węzły `lens_green/orange/red/white/blue/dark`, ustawiane w slotach wg przepisu |
| `c_sig_mast` | 1 + 4 tekstury | części `base/shaft/top`, `shaft` skalowany (grupy GI-GV), malowanie M1-M4 jako osobne tekstury `shaft` |
| `c_sig_ladder` | 1 | drabinka z koszem (skalowana) |
| `c_sig_arm` | 1 | wysięgnik z obejmą |
| `c_sig_band` | 1 | pas świetlny |
| `c_sig_plate` | 1 | tabliczka opisowa |
| `c_sig_found_conc`, `_steel`, `c_sig_foot_low` | 3 | fundamenty i podstawa karzełka |
| `signals.txt` | przepisy | który moduł, soczewki w slotach, słup, montaż, grupa wysokości, akcesoria |
Montaż w grze robi Developer (przepis `signals.txt`); jedna kombinacja = jeden wpis, nie jeden model. Poza zakresem na razie: tarcze kształtowe (ramię, tarcza pomarańczowa/niebieska), wskaźniki W.
