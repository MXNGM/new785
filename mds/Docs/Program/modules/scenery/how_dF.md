# scenery (`Source/game/src`)
scenery_visuals, platform_visuals, prop_visuals, track_visuals (podkłady do 72 m, anizotropia 16x), vegetation (`GrassField` płaty co 2,2 m w 200 m, strefy `veg`, `zoneBushes`), tree_models, tree_impostor (od 200 m), sky.hpp (equirect, `assets/pack/soft_skies/sky/sky.txt`).
Zasięg drzew: `trees.distance`. LOD: tor > 500 m pas, budynki/drogi > 600 m paleta, las > 1,5 km bryły (`kCarpetDistance`). Zestawy instancji = jeden multi-draw (`cmd::DrawIndexedIndirect`).
Roślinność z `assets/pack/retro_nature`. Bez wiat peronowych, bez pasa lasu wokół stacji.
