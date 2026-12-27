#include "te/dyn/cab_keys.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>

namespace te::dyn {

namespace {
struct Key {
    std::string_view key;
    std::string_view label;
    std::string_view device;  // device type of the simulation, "" = none yet
    std::string_view lamp;    // lamp control that follows the device
    double scale;
    bool battery;
    bool running;
};

constexpr Key kKeys[] = {
    {"mainctrl", "Nastawnik jazdy", "", "", 1, false, false},
    {"jointctrl", "Nastawnik jazdy i hamowania", "", "", 1, false, false},
    {"scndctrl", "Nastawnik bocznikowania", "", "", 1, false, false},
    {"dirkey", "Nawrotnik", "", "", 1, false, false},
    {"reverserkey", "Kluczyk nawrotnika", "", "", 1, false, false},
    {"brakectrl", "Kran hamulca zasadniczego", "", "", 1, false, false},
    {"localbrake", "Hamulec pomocniczy", "", "", 1, false, false},
    {"manualbrake", "Hamulec reczny", "", "", 1, false, false},
    {"brakeprofile_sw", "Rodzaj hamulca (G/P/R)", "", "", 1, false, false},
    {"brakeprofileg_sw", "Hamulec G (towarowy)", "brakeprofile", "i-brakeprofileg", 0.85, true, false},
    {"brakeprofilep_sw", "Hamulec P (osobowy)", "brakeprofile", "i-brakeprofilep", 1.0, true, false},
    {"brakeprofiler_sw", "Hamulec R (pospieszny)", "brakeprofile", "i-brakeprofiler", 1.15, true, false},
    {"brakeopmode_sw", "Tryb pracy hamulca", "", "", 1, false, false},
    {"antislip_bt", "Hamulec przeciwposlizgowy", "antislip", "", 1, true, false},
    {"epbrake_bt", "Hamulec EP", "", "", 1, false, false},
    {"releaser_bt", "Odluzniacz", "", "", 1, false, false},
    {"pneumaticswitch", "Przelacznik pneumatyczny", "", "", 1, false, false},
    {"alarmchain", "Hamulec bezpieczenstwa", "", "", 1, false, false},
    {"springbrakeon_bt", "Hamulec sprezynowy: zaciagnij", "", "", 1, false, false},
    {"springbrakeoff_bt", "Hamulec sprezynowy: zwolnij", "", "", 1, false, false},
    {"springbraketoggle_bt", "Hamulec sprezynowy: przelacz", "", "", 1, false, false},
    {"battery_sw", "Akumulator", "", "", 1, false, false},
    {"batteryon_sw", "Akumulator: wlacz", "", "", 1, false, false},
    {"batteryoff_sw", "Akumulator: wylacz", "", "", 1, false, false},
    {"fuelpump_sw", "Pompa paliwa", "", "", 1, false, false},
    {"oilpump_sw", "Pompa oleju", "", "", 1, false, false},
    {"oilfuelpump_sw", "Pompa oleju i paliwa", "", "", 1, false, false},
    {"waterpump_sw", "Pompa wody", "", "", 1, false, false},
    {"waterpumpbreaker_sw", "Wylacznik pompy wody", "", "", 1, false, false},
    {"waterheater_sw", "Podgrzewacz wody", "", "", 1, false, false},
    {"waterheaterbreaker_sw", "Wylacznik podgrzewacza wody", "", "", 1, false, false},
    {"watercircuitslink_sw", "Polaczenie obiegow wody", "", "", 1, false, false},
    {"coolingfans_sw", "Wentylatory chlodnicy", "", "", 1, false, false},
    {"main_on_bt", "Rozruch (start silnika)", "", "", 1, false, false},
    {"main_off_bt", "Stop silnika", "", "", 1, false, false},
    {"main_sw", "Wylacznik glowny", "", "", 1, false, false},
    {"mainb_on_bt", "Wylacznik glowny B: wlacz", "", "", 1, false, false},
    {"mainb_off_bt", "Wylacznik glowny B: wylacz", "", "", 1, false, false},
    {"fuse_bt", "Bezpiecznik nadmiarowy (reset)", "", "", 1, false, false},
    {"converter_sw", "Przetwornica", "", "", 1, false, false},
    {"converteroff_sw", "Przetwornica: wylacz", "", "", 1, false, false},
    {"converterfuse_bt", "Bezpiecznik przetwornicy", "", "", 1, false, false},
    {"compressor_sw", "Sprezarka", "", "", 1, false, false},
    {"compressorlocal_sw", "Sprezarka lokalna", "", "", 1, false, false},
    {"motorblowersfront_sw", "Dmuchawy silnikow: przod", "blower", "i-motorblowers", 1, true, true},
    {"motorblowersrear_sw", "Dmuchawy silnikow: tyl", "blower", "", 1, true, true},
    {"motorblowersalloff_sw", "Dmuchawy silnikow: wylacz wszystkie", "blowersoff", "", 1, false, false},
    {"trainheating_sw", "Ogrzewanie pociagu", "heating", "i-trainheating", 1, true, true},
    {"maxcurrent_sw", "Ograniczenie pradu", "maxcurrent", "", 0.6, true, false},
    {"nextcurrent_sw", "Nastepny prog pradu", "", "", 1, false, false},
    {"radio_sw", "Radio", "radio", "i-radio", 1, true, false},
    {"radioon_sw", "Radio: wlacz", "radio", "i-radio", 1, true, false},
    {"radiooff_sw", "Radio: wylacz", "", "", 1, false, false},
    {"radiofuse_sw", "Bezpiecznik radia", "", "", 1, false, false},
    {"radiochannel_sw", "Radio: kanal (1-10)", "", "", 1, false, false},
    {"radiochannelprev_sw", "Radio: kanal -", "", "", 1, false, false},
    {"radiochannelnext_sw", "Radio: kanal +", "", "", 1, false, false},
    {"radiovolume_sw", "Radio: glosnosc", "", "", 1, false, false},
    {"radiovolumeprev_sw", "Radio: glosnosc -", "", "", 1, false, false},
    {"radiovolumenext_sw", "Radio: glosnosc +", "", "", 1, false, false},
    {"radiostop_sw", "RADIOSTOP", "radiostop", "i-radiostop", 1, true, false},
    {"radiotest_sw", "Radio: test", "", "", 1, false, false},
    {"radiocall1_sw", "ZEW 1 (wywolanie)", "", "", 1, false, false},
    {"radiocall3_sw", "ZEW 3 (wywolanie)", "", "", 1, false, false},
    {"security_reset_bt", "Czuwak (kasowanie)", "", "", 1, false, false},
    {"shp_reset_bt", "SHP (kasowanie)", "", "", 1, false, false},
    {"sand_bt", "Piasecznica", "", "", 1, false, false},
    {"autosandallow_sw", "Automatyczne piaskowanie", "", "", 1, false, false},
    {"horn_bt", "Syrena", "", "", 1, false, false},
    {"hornlow_bt", "Syrena: niski ton", "", "", 1, false, false},
    {"hornhigh_bt", "Syrena: wysoki ton", "hornhigh", "", 1, false, false},
    {"whistle_bt", "Gwizdawka (wysoki ton)", "hornhigh", "", 1, false, false},
    {"cablight_sw", "Oswietlenie kabiny", "", "", 1, false, false},
    {"cablightdim_sw", "Oswietlenie kabiny: sciemnianie", "", "", 1, false, false},
    {"instrumentlight_sw", "Oswietlenie przyrzadow", "", "", 1, false, false},
    {"dashboardlight_sw", "Oswietlenie pulpitu", "", "", 1, false, false},
    {"timetablelight_sw", "Oswietlenie rozkladu jazdy", "", "", 1, false, false},
    {"compartmentlights_sw", "Oswietlenie przedzialu", "", "", 1, false, false},
    {"lights_sw", "Swiatla", "", "", 1, false, false},
    {"leftlight_sw", "Swiatlo lewe (przod)", "", "", 1, false, false},
    {"rightlight_sw", "Swiatlo prawe (przod)", "", "", 1, false, false},
    {"upperlight_sw", "Swiatlo gorne (przod)", "", "", 1, false, false},
    {"rearleftlight_sw", "Swiatlo lewe (tyl)", "", "", 1, false, false},
    {"rearrightlight_sw", "Swiatlo prawe (tyl)", "", "", 1, false, false},
    {"rearupperlight_sw", "Swiatlo gorne (tyl)", "", "", 1, false, false},
    {"leftend_sw", "Tarcza konca pociagu lewa (przod)", "", "", 1, false, false},
    {"rightend_sw", "Tarcza konca pociagu prawa (przod)", "", "", 1, false, false},
    {"rearleftend_sw", "Tarcza konca pociagu lewa (tyl)", "", "", 1, false, false},
    {"rearrightend_sw", "Tarcza konca pociagu prawa (tyl)", "", "", 1, false, false},
    {"dimheadlights_sw", "Swiatla mijania", "", "", 1, false, false},
    {"moderndimmer_sw", "Przyciemnianie swiatel", "", "", 1, false, false},
    {"mirrors_sw", "Lusterka", "", "", 1, false, false},
    {"wipers_sw", "Wycieraczki", "", "", 1, false, false},
    {"signalling_sw", "Sygnalizacja", "", "", 1, false, false},
    {"departure_signal_bt", "Sygnal odjazdu", "", "", 1, false, false},
    {"cabactivation_sw", "Aktywacja kabiny", "", "", 1, false, false},
    {"door_left_sw", "Drzwi lewe", "", "", 1, false, false},
    {"door_right_sw", "Drzwi prawe", "", "", 1, false, false},
    {"doorleftpermit_sw", "Zezwolenie na drzwi lewe", "", "", 1, false, false},
    {"doorrightpermit_sw", "Zezwolenie na drzwi prawe", "", "", 1, false, false},
    {"doormode_sw", "Tryb drzwi", "", "", 1, false, false},
    {"dooralloff_sw", "Drzwi: zamknij wszystkie", "", "", 1, false, false},
    {"doorallon_sw", "Drzwi: otworz wszystkie", "", "", 1, false, false},
    {"doorstep_sw", "Stopnie drzwi", "", "", 1, false, false},
    {"couplingdisconnect_sw", "Rozprzeganie sprzegu", "", "", 1, false, false},
    {"couplingdisconnectback_sw", "Rozprzeganie sprzegu (tyl)", "", "", 1, false, false},
    {"tempomat_sw", "Tempomat", "", "", 1, false, false},
    {"tempomatoff_sw", "Tempomat: wylacz", "", "", 1, false, false},
    {"speedinc_bt", "Predkosc zadana +", "", "", 1, false, false},
    {"speeddec_bt", "Predkosc zadana -", "", "", 1, false, false},
    {"stlinoff_bt", "Styczniki liniowe: wylacz", "", "", 1, false, false},
    {"pantfront_sw", "Pantograf przedni", "", "", 1, false, false},
    {"pantrear_sw", "Pantograf tylny", "", "", 1, false, false},
    {"pantselect_sw", "Wybor pantografu", "", "", 1, false, false},
    {"pantcompressor_sw", "Sprezarka pantografow", "", "", 1, false, false},
    {"helper_bt", "Przycisk pomocniczy", "", "", 1, false, false},
    {"distancecounter_sw", "Licznik drogi", "", "", 1, false, false},
    {"relayreset1_bt", "Przekaznik: reset 1", "", "", 1, false, false},
    {"relayreset2_bt", "Przekaznik: reset 2", "", "", 1, false, false},
    {"relayreset3_bt", "Przekaznik: reset 3", "", "", 1, false, false},
    {"tachometer", "Predkosciomierz", "", "", 1, false, false},
    {"hvoltage", "Napiecie", "", "", 1, false, false},
    {"hvcurrent1", "Prad", "", "", 1, false, false},
    {"brakepress", "Cisnienie w cylindrach", "", "", 1, false, false},
    {"pipepress", "Cisnienie w przewodzie glownym", "", "", 1, false, false},
    {"compressor", "Cisnienie w zbiorniku glownym", "", "", 1, false, false},
    {"oilpress", "Cisnienie oleju", "", "", 1, false, false},
    {"water1temp", "Temperatura wody 1", "", "", 1, false, false},
    {"water2temp", "Temperatura wody 2", "", "", 1, false, false},
    {"enrot1m", "Obroty silnika 1", "", "", 1, false, false},
    {"enrot2m", "Obroty silnika 2", "", "", 1, false, false},
    {"heatingvoltage", "Napiecie ogrzewania", "", "", 1, false, false},
    {"heatingcurrent", "Prad ogrzewania", "", "", 1, false, false},
};

std::string lower(std::string_view s) {
    std::string out(s);
    std::transform(out.begin(), out.end(), out.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return out;
}

const Key* find(std::string_view key) {
    const std::string k = lower(key);
    for (const Key& e : kKeys) {
        if (e.key == k) return &e;
    }
    return nullptr;
}

std::string numberSuffix(const std::string& k, std::size_t from) {
    std::string n;
    for (std::size_t i = from; i < k.size() && std::isdigit(static_cast<unsigned char>(k[i])); ++i) n += k[i];
    return n;
}

std::string humanize(std::string k) {
    for (const char* suffix : {"_sw", "_bt"}) {
        const std::string s = suffix;
        if (k.size() > s.size() && k.ends_with(s)) k.resize(k.size() - s.size());
    }
    std::replace(k.begin(), k.end(), '_', ' ');
    std::replace(k.begin(), k.end(), '-', ' ');
    if (!k.empty()) k[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(k[0])));
    return k;
}
} // namespace

std::string cabLabel(std::string_view key) {
    const std::string k = lower(key);
    if (const Key* e = find(k)) return std::string(e->label);
    if (k.starts_with("i-")) {
        if (const Key* e = find(k.substr(2) + "_sw")) return "Kontrolka: " + std::string(e->label);
        return "Kontrolka: " + humanize(k.substr(2));
    }
    if (k.starts_with("universal")) return "Uniwersalny " + numberSuffix(k, 9);
    if (k.starts_with("speedbutton")) return "Przycisk predkosci " + numberSuffix(k, 11);
    if (k.starts_with("invertertoggle")) return "Falownik " + numberSuffix(k, 14) + ": przelacz";
    if (k.starts_with("inverterenable")) return "Falownik " + numberSuffix(k, 14) + ": wlacz";
    if (k.starts_with("inverterdisable")) return "Falownik " + numberSuffix(k, 15) + ": wylacz";
    return humanize(k);
}

std::vector<DeviceDef> autoDevices(const std::vector<std::string>& names, const std::vector<DeviceDef>& explicitDevices) {
    std::vector<DeviceDef> out;
    const auto has = [&](const std::string& n) { return std::find(names.begin(), names.end(), n) != names.end(); };
    for (const std::string& name : names) {
        const Key* e = find(name);
        if (!e || e->device.empty()) continue;
        const bool taken = std::any_of(explicitDevices.begin(), explicitDevices.end(), [&](const DeviceDef& d) { return d.control == name; });
        if (taken) continue;
        DeviceDef d;
        d.type = std::string(e->device);
        d.control = name;
        if (!e->lamp.empty() && has(std::string(e->lamp))) {
            const bool lampUsed = std::any_of(explicitDevices.begin(), explicitDevices.end(), [&](const DeviceDef& x) { return x.lamp == e->lamp; }) ||
                                  std::any_of(out.begin(), out.end(), [&](const DeviceDef& x) { return x.lamp == e->lamp; });
            if (!lampUsed) d.lamp = std::string(e->lamp);
        }
        d.needsBattery = e->battery;
        d.needsRunning = e->running;
        d.scale = e->scale;
        out.push_back(std::move(d));
    }
    return out;
}

} // namespace te::dyn
