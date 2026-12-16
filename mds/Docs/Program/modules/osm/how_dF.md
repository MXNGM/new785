# osm (`Source/engine/osm`)
Generator stacji z OpenStreetMap w C++ (`te::osm`): gzip (inflate z stb_image), osm_json (Overpass), station_generator, station_merge (`<stacja>.stn.gen`, scalanie trójstronne po liniach; tor per odcinek, 1 cm; fallback tor w całości).
Zgodność ze wzorcem: `Tools/station_gen.py`, test `tests/test_station_gen_cpp.py`. CLI: `Tools/stationgen`.
Pułapki: ban IP overpass-api.de; mirror `https://overpass.private.coffee/api/interpreter`.
