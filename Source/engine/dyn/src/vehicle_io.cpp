#include "te/dyn/vehicle_io.hpp"

#include <charconv>
#include <cmath>
#include <format>
#include <fstream>
#include <sstream>
#include <variant>

namespace te::dyn {
namespace {

struct Num {
    double VehicleDef::*member = nullptr;
    double AirBrakeDef::*air = nullptr;
    double CouplerDef::*coupler = nullptr;
    double DieselDef::*diesel = nullptr;
    double scale = 1.0; // file unit -> SI
};
struct Field {
    std::string_view key;
    std::variant<Num, int VehicleDef::*, bool DieselDef::*, bool AirBrakeDef::*, bool VehicleDef::*, std::string VehicleDef::*, int> target;
    std::string_view comment;
};
constexpr int kDriverValve = 1, kDistributor = 2;

Num v(double VehicleDef::*m, double scale = 1.0) { return {m, nullptr, nullptr, nullptr, scale}; }
Num a(double AirBrakeDef::*m, double scale = 1.0) { return {nullptr, m, nullptr, nullptr, scale}; }
Num c(double CouplerDef::*m, double scale = 1.0) { return {nullptr, nullptr, m, nullptr, scale}; }
Num dd(double DieselDef::*m, double scale = 1.0) { return {nullptr, nullptr, nullptr, m, scale}; }

const std::vector<Field>& fields() {
    static const std::vector<Field> f{
        {"name", &VehicleDef::name, "identifier"},
        {"label", &VehicleDef::label, "series painted on the sides"},
        {"mass_t", v(&VehicleDef::mass, 1000.0), "incl. load"},
        {"length_m", v(&VehicleDef::length), "over buffers"},
        {"width_m", v(&VehicleDef::width), ""},
        {"height_m", v(&VehicleDef::height), "body above the floor"},
        {"axle_base_m", v(&VehicleDef::axleBase), "outer axles / bogie pivots"},
        {"gauge_m", v(&VehicleDef::gauge), ""},
        {"rolling_resistance_n_per_t", v(&VehicleDef::rollingResistance), ""},
        {"drag_area_m2", v(&VehicleDef::dragArea), "Cd * frontal area"},
        {"max_brake_force_kn", v(&VehicleDef::maxBrakeForce, 1000.0), "at max cylinder pressure"},
        {"hand_brake_force_kn", v(&VehicleDef::handBrakeForce, 1000.0), "0 = no hand brake"},
        {"notches", &VehicleDef::notches, "0 = unpowered"},
        {"brake_notches", &VehicleDef::brakeNotches, "controller positions -1..-n = independent brake"},
        {"max_tractive_force_kn", v(&VehicleDef::maxTractiveForce, 1000.0), "starting"},
        {"max_power_kw", v(&VehicleDef::maxPower, 1000.0), "at the rail"},
        {"max_speed_kmh", v(&VehicleDef::maxSpeed, 1.0 / 3.6), ""},
        {"adhesion_mass_t", v(&VehicleDef::adhesionMass, 1000.0), ""},
        {"adhesion", v(&VehicleDef::adhesion), "usable coefficient, dry rail"},
        {"sander", &VehicleDef::sander, "0 | 1"},
        {"axles", &VehicleDef::axles, ""},
        {"rigid_frame", &VehicleDef::rigidFrame, "0 = bogies, 1 = axles in one frame"},
        {"air.driver_valve", kDriverValve, "none | fv4a | w"},
        {"air.distributor", kDistributor, "none | est | triple"},
        {"air.pipe_l_per_m", a(&AirBrakeDef::pipePerMeter), ""},
        {"air.aux_l", a(&AirBrakeDef::auxVolume), "ZP"},
        {"air.cylinder_l", a(&AirBrakeDef::cylinderVolume), "CH incl. piping"},
        {"air.control_l", a(&AirBrakeDef::controlVolume), "ZS (ESt)"},
        {"air.max_cylinder_bar", a(&AirBrakeDef::maxCylinder), ""},
        {"air.apply_s", a(&AirBrakeDef::applyTime), "CH to 95 %"},
        {"air.release_s", a(&AirBrakeDef::releaseTime), "CH to 0.4 bar"},
        {"air.leak", a(&AirBrakeDef::leak), "L/s per bar"},
        {"air.running_bar", a(&AirBrakeDef::runningPressure), ""},
        {"air.main_l", a(&AirBrakeDef::mainVolume), "ZG"},
        {"air.compressor_l_per_s", a(&AirBrakeDef::compressorRate), "free air"},
        {"air.governor_on_bar", a(&AirBrakeDef::governorOn), ""},
        {"air.governor_off_bar", a(&AirBrakeDef::governorOff), ""},
        {"air.independent_brake", &AirBrakeDef::independentBrake, "0 | 1"},
        {"diesel.present", &DieselDef::present, "0 = traction at once, 1 = engine start-up sequence"},
        {"diesel.idle_rpm", dd(&DieselDef::idleRpm), ""},
        {"diesel.max_rpm", dd(&DieselDef::maxRpm), ""},
        {"diesel.crank_rpm", dd(&DieselDef::crankRpm), ""},
        {"diesel.crank_s", dd(&DieselDef::crankSeconds), ""},
        {"diesel.rpm_up_per_s", dd(&DieselDef::rpmUpRate), ""},
        {"diesel.rpm_down_per_s", dd(&DieselDef::rpmDownRate), ""},
        {"diesel.min_oil_start_bar", dd(&DieselDef::minOilStart), ""},
        {"diesel.min_fuel_start_bar", dd(&DieselDef::minFuelStart), ""},
        {"diesel.min_oil_run_bar", dd(&DieselDef::minOilRun), ""},
        {"diesel.oil_idle_bar", dd(&DieselDef::oilPressureIdle), ""},
        {"diesel.oil_rated_bar", dd(&DieselDef::oilPressureRated), ""},
        {"diesel.idle_notch_share", dd(&DieselDef::idleNotchShare), "controller travel that runs at idle speed"},
        {"diesel.min_start_charge", dd(&DieselDef::minStartCharge), ""},
        {"diesel.fuel_tank_l", dd(&DieselDef::fuelTank), ""},
        {"diesel.idle_fuel_l_per_h", dd(&DieselDef::idleFuelRate), ""},
        {"diesel.full_fuel_l_per_h", dd(&DieselDef::fullFuelRate), ""},
        {"diesel.idle_heat_kw", dd(&DieselDef::idleHeat, 1000.0), ""},
        {"diesel.rpm_heat_kw", dd(&DieselDef::rpmHeat, 1000.0), ""},
        {"diesel.load_heat_kw", dd(&DieselDef::loadHeat, 1000.0), ""},
        {"diesel.coolant_mj_per_k", dd(&DieselDef::coolantCapacity, 1000000.0), ""},
        {"diesel.radiator_w_per_k", dd(&DieselDef::radiator), ""},
        {"diesel.fan_gain", dd(&DieselDef::fanGain), ""},
        {"diesel.shutters_open_c", dd(&DieselDef::shuttersOpenAt), ""},
        {"diesel.shutters_close_c", dd(&DieselDef::shuttersCloseAt), ""},
        {"diesel.fan_on_c", dd(&DieselDef::fanOnAt), ""},
        {"diesel.fan_off_c", dd(&DieselDef::fanOffAt), ""},
        {"diesel.coolant_warn_c", dd(&DieselDef::coolantWarn), ""},
        {"diesel.coolant_trip_c", dd(&DieselDef::coolantTrip), ""},
        {"diesel.continuous_current", dd(&DieselDef::continuousCurrent), ""},
        {"diesel.motor_rise_k", dd(&DieselDef::motorRise), ""},
        {"diesel.motor_tau_s", dd(&DieselDef::motorTau), ""},
        {"diesel.motor_trip_c", dd(&DieselDef::motorTrip), ""},
        {"diesel.motor_reset_c", dd(&DieselDef::motorReset), ""},
        {"diesel.vigilance_interval_s", dd(&DieselDef::vigilanceInterval), ""},
        {"diesel.vigilance_warning_s", dd(&DieselDef::vigilanceWarning), ""},
        {"diesel.vigilance_speed_ms", dd(&DieselDef::vigilanceSpeed), ""},
        {"diesel.excitation_up_s", dd(&DieselDef::excitationUpS), "generator excitation lag, 0 = at once"},
        {"diesel.excitation_down_s", dd(&DieselDef::excitationDownS), ""},
        {"diesel.power_exponent", dd(&DieselDef::powerExponent), "engine power ~ (rpm / max)^n, 0 = off"},
        {"diesel.hyperbola_speed_ms", dd(&DieselDef::hyperbolaSpeed), "below: current limit, above: power limit"},
        {"coupler.slack_mm", c(&CouplerDef::slack, 0.001), ""},
        {"coupler.tension_kn_per_mm", c(&CouplerDef::tensionStiffness, 1.0e6), ""},
        {"coupler.buffer_kn_per_mm", c(&CouplerDef::bufferStiffness, 1.0e6), ""},
        {"coupler.buffer_stroke_mm", c(&CouplerDef::bufferStroke, 0.001), ""},
        {"coupler.solid_kn_per_mm", c(&CouplerDef::solidStiffness, 1.0e6), ""},
        {"coupler.damping_kns_per_m", c(&CouplerDef::damping, 1000.0), ""},
    };
    return f;
}

double& numRef(VehicleDef& d, const Num& n) {
    if (n.member) return d.*n.member;
    if (n.air) return d.air.*n.air;
    if (n.diesel) return d.diesel.*n.diesel;
    return d.coupler.*n.coupler;
}

std::string_view trim(std::string_view s) {
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t')) s.remove_prefix(1);
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r')) s.remove_suffix(1);
    return s;
}

std::string_view valveName(DriverValve v) {
    return v == DriverValve::OerlikonFV4a ? "fv4a" : v == DriverValve::WestinghouseW ? "w" : "none";
}
std::string_view distributorName(Distributor d) {
    return d == Distributor::OerlikonESt ? "est" : d == Distributor::WestinghouseTriple ? "triple" : "none";
}

} // namespace

Result<VehicleDef> parseVehicleDef(std::string_view text) {
    VehicleDef d;
    int lineNo = 0;
    while (!text.empty()) {
        const std::size_t nl = text.find('\n');
        std::string_view line = text.substr(0, nl);
        text = nl == std::string_view::npos ? std::string_view{} : text.substr(nl + 1);
        ++lineNo;
        if (const std::size_t hash = line.find('#'); hash != std::string_view::npos) line = line.substr(0, hash);
        line = trim(line);
        if (line.empty()) continue;
        const std::size_t eq = line.find('=');
        if (eq == std::string_view::npos) return Error{std::format("line {}: expected 'key = value'", lineNo)};
        const std::string_view key = trim(line.substr(0, eq));
        const std::string_view value = trim(line.substr(eq + 1));
        if (key == "device") {
            std::istringstream ds{std::string(value)};
            DeviceDef dev;
            ds >> dev.type >> dev.control;
            if (dev.type.empty() || dev.control.empty()) return Error{std::format("line {}: device needs 'type control [lamp=name] [needs=battery,running]'", lineNo)};
            dev.needsBattery = false;
            for (std::string opt; ds >> opt;) {
                if (opt.starts_with("lamp=")) dev.lamp = opt.substr(5);
                else if (opt.starts_with("minrpm=")) dev.minRpm = std::atof(opt.c_str() + 7);
                else if (opt.starts_with("scale=")) dev.scale = std::clamp(std::atof(opt.c_str() + 6), 0.0, 2.0);
                else if (opt.starts_with("power_kw=")) dev.powerKw = std::max(0.0, std::atof(opt.c_str() + 9));
                else if (opt.starts_with("needs=")) {
                    dev.needsBattery = opt.find("battery") != std::string::npos;
                    dev.needsRunning = opt.find("running") != std::string::npos;
                } else return Error{std::format("line {}: unknown device option '{}'", lineNo, opt)};
            }
            if (d.devices.size() >= 16) return Error{std::format("line {}: at most 16 devices", lineNo)};
            d.devices.push_back(std::move(dev));
            continue;
        }
        const Field* field = nullptr;
        for (const Field& f : fields()) {
            if (f.key == key) field = &f;
        }
        if (!field) return Error{std::format("line {}: unknown key '{}'", lineNo, key)};
        auto number = [&](double& out) {
            const auto r = std::from_chars(value.data(), value.data() + value.size(), out);
            return r.ec == std::errc{} && r.ptr == value.data() + value.size() && std::isfinite(out);
        };
        bool ok = true;
        if (const auto* n = std::get_if<Num>(&field->target)) {
            double x = 0.0;
            ok = number(x);
            if (ok) numRef(d, *n) = x * n->scale;
        } else if (const auto* i = std::get_if<int VehicleDef::*>(&field->target)) {
            double x = 0.0;
            ok = number(x) && x >= 0.0 && x == std::floor(x);
            if (ok) d.*(*i) = static_cast<int>(x);
        } else if (const auto* b = std::get_if<bool AirBrakeDef::*>(&field->target)) {
            ok = value == "0" || value == "1";
            if (ok) d.air.*(*b) = value == "1";
        } else if (const auto* db = std::get_if<bool DieselDef::*>(&field->target)) {
            ok = value == "0" || value == "1";
            if (ok) d.diesel.*(*db) = value == "1";
        } else if (const auto* vb = std::get_if<bool VehicleDef::*>(&field->target)) {
            ok = value == "0" || value == "1";
            if (ok) d.*(*vb) = value == "1";
        } else if (const auto* s = std::get_if<std::string VehicleDef::*>(&field->target)) {
            d.*(*s) = std::string(value);
        } else if (std::get<int>(field->target) == kDriverValve) {
            ok = value == "none" || value == "fv4a" || value == "w";
            d.air.driverValve = value == "fv4a" ? DriverValve::OerlikonFV4a
                                : value == "w"  ? DriverValve::WestinghouseW
                                                : DriverValve::None;
        } else {
            ok = value == "none" || value == "est" || value == "triple";
            d.air.distributor = value == "est"      ? Distributor::OerlikonESt
                                : value == "triple" ? Distributor::WestinghouseTriple
                                                    : Distributor::None;
        }
        if (!ok) return Error{std::format("line {}: bad value '{}' for {}", lineNo, value, key)};
    }
    if (d.mass <= 0.0 || d.length <= 0.0 || d.axleBase <= 0.0 || d.axleBase >= d.length || d.gauge <= 0.0) {
        return Error{"mass, length, gauge and axle_base (< length) must be positive"};
    }
    if (d.adhesionMass <= 0.0) d.adhesionMass = d.mass;
    return d;
}

std::string formatVehicleDef(const VehicleDef& def) {
    VehicleDef& d = const_cast<VehicleDef&>(def); // numRef only reads here
    std::string out = "# 785 vehicle definition (units in the key names)\n";
    for (const Field& f : fields()) {
        std::string value;
        if (const auto* n = std::get_if<Num>(&f.target)) {
            value = std::format("{:.6g}", numRef(d, *n) / n->scale);
        } else if (const auto* i = std::get_if<int VehicleDef::*>(&f.target)) {
            value = std::to_string(d.*(*i));
        } else if (const auto* b = std::get_if<bool AirBrakeDef::*>(&f.target)) {
            value = d.air.*(*b) ? "1" : "0";
        } else if (const auto* db = std::get_if<bool DieselDef::*>(&f.target)) {
            value = d.diesel.*(*db) ? "1" : "0";
        } else if (const auto* vb = std::get_if<bool VehicleDef::*>(&f.target)) {
            value = d.*(*vb) ? "1" : "0";
        } else if (const auto* s = std::get_if<std::string VehicleDef::*>(&f.target)) {
            value = d.*(*s);
        } else if (std::get<int>(f.target) == kDriverValve) {
            value = valveName(d.air.driverValve);
        } else {
            value = distributorName(d.air.distributor);
        }
        out += std::format("{} = {}", f.key, value);
        if (!f.comment.empty()) out += std::format("  # {}", f.comment);
        out += '\n';
    }
    for (const DeviceDef& dev : def.devices) {
        out += std::format("device = {} {}", dev.type, dev.control);
        if (!dev.lamp.empty()) out += " lamp=" + dev.lamp;
        if (dev.minRpm > 0.0) out += std::format(" minrpm={:g}", dev.minRpm);
        if (dev.scale != 1.0) out += std::format(" scale={:g}", dev.scale);
        if (dev.powerKw > 0.0) out += std::format(" power_kw={:g}", dev.powerKw);
        if (dev.needsBattery || dev.needsRunning) {
            out += std::string(" needs=") + (dev.needsBattery ? "battery" : "") + (dev.needsBattery && dev.needsRunning ? "," : "") +
                   (dev.needsRunning ? "running" : "");
        }
        out += '\n';
    }
    return out;
}

Result<VehicleDef> loadVehicleDef(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return Error{"cannot open " + path.string()};
    std::stringstream ss;
    ss << in.rdbuf();
    auto r = parseVehicleDef(ss.str());
    if (!r) return Error{path.filename().string() + ": " + r.error().message};
    return r;
}

Result<bool> saveVehicleDef(const std::filesystem::path& path, const VehicleDef& def) {
    std::ofstream out(path, std::ios::binary);
    if (!out) return Error{"cannot write " + path.string()};
    out << formatVehicleDef(def);
    return true;
}

std::vector<std::pair<std::string, VehicleDef>> builtinVehicles() {
    return {{"lxd2", lxd2()},
            {"wls150", wls150()},
            {"sm42", sm42()},
            {"wagon785_loaded", testWagon785(true)},
            {"wagon785_empty", testWagon785(false)},
            {"wagon1435_loaded", testWagon1435(true)},
            {"wagon1435_empty", testWagon1435(false)}};
}

} // namespace te::dyn
