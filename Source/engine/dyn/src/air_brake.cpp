#include "te/dyn/air_brake.hpp"

#include "te/core/assert.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace te::dyn {
namespace {
constexpr int kSubsteps = 4;
// Conductances [L/s per bar of difference]. Linear flows integrated exactly (exponential),
// so every exchange is stable for any step.
constexpr double kHose = 1500.0;       // brake pipe between vehicles (hoses, couplings)
constexpr double kRelayFV4a = 80.0;    // FV4a relay valve feeding / venting the pipe
constexpr double kFill = 40.0;         // Fill position: main reservoir straight into the pipe
constexpr double kFillLimitFV4a = 6.0; // FV4a Fill: pipe pressure limit at the loco [bar]
constexpr double kReleaser = 10.0;     // odluźniacz: vent of ZS (ESt) [L/s per bar]; ASSUMPTION: ~1-2 s pull releases the loco
constexpr double kFeedValveW = 20.0;   // W valve Running: feed valve
constexpr double kServiceW = 6.0;      // W valve Service: service vent orifice
constexpr double kEmergency = 60.0;    // emergency vent
constexpr double kOpenCock = 60.0;     // open end cock without a hose joined
constexpr double kControlCharge = 0.3; // pipe -> ZS
constexpr double kAuxCharge = 1.5;     // pipe -> ZP (through the distributor's check valve)
// FV4a equalizing reservoir rates [bar/s].
constexpr double kZwService = 0.3;
constexpr double kZwRecharge = 0.5;
constexpr double kOverchargeDecay = 0.4 / 180.0; // overcharge removed slowly, below distributor sensitivity
constexpr double kOvercharge = 0.4;
// Distributors.
constexpr double kEStSensitivity = 0.15;   // ZS - PG needed to start braking [bar]
constexpr double kEStFollow = 0.004;       // slower drops are followed by ZS (insensitivity) [bar/s]
constexpr double kFullService = 1.5;       // pipe reduction for maximum cylinder pressure [bar]
constexpr double kQuickService = 0.3;      // local pipe drop taken by the ESt accelerator [bar]
constexpr double kTripleApply = 0.1;       // pipe below ZP by this -> triple valve applies
constexpr double kTripleRelease = 0.15;    // pipe above ZP by this -> releases

// Moves air from a to b through conductance c for dt (exact for linear flow), at most maxAmount
// [bar*L]. Returns the amount moved (negative = b to a).
double exchange(double& pa, double va, double& pb, double vb, double c, double dt,
                double maxAmount = std::numeric_limits<double>::infinity()) {
    const double k = 1.0 / va + 1.0 / vb;
    double q = (pa - pb) * (1.0 - std::exp(-c * dt * k)) / k;
    q = std::min(q, maxAmount);
    pa -= q / va;
    pb += q / vb;
    return q;
}

// Vents a volume towards `floor` (atmosphere = 0) through conductance c.
void ventTo(double& p, double v, double floor, double c, double dt) {
    if (p > floor) p = floor + (p - floor) * std::exp(-c * dt / v);
}

// Connection of the pipe cell to a fixed pressure, solved implicitly with the pipe.
struct Port {
    double g = 0.0;      // conductance
    double target = 0.0; // pressure on the other side
    bool fromMain = false;
};

Port driversValve(const AirBrakeDef& d, AirState& s, const AirControls& c, double dt) {
    const double run = d.runningPressure;
    auto feed = [&](double g, double target) {
        target = std::min(target, s.main);
        return s.pipe < target ? Port{g, target, true} : Port{};
    };
    switch (d.driverValve) {
    case DriverValve::None:
        return {};
    case DriverValve::WestinghouseW:
        switch (c.valve) {
        case ValvePosition::Fill: return feed(kFill, s.main);
        case ValvePosition::Running: return feed(kFeedValveW, run);
        case ValvePosition::Lap: return {};
        case ValvePosition::Service: return {kServiceW, 0.0, false};
        case ValvePosition::Emergency: return {kEmergency, 0.0, false};
        }
        return {};
    case DriverValve::OerlikonFV4a: {
        double& zw = s.equalizing;
        switch (c.valve) {
        case ValvePosition::Fill:
            zw = std::max(zw, run + kOvercharge); // remembered overcharge, removed slowly in Running
            return feed(kFill, kFillLimitFV4a);
        case ValvePosition::Running:
            zw = zw > run ? std::max(run, zw - kOverchargeDecay * dt) : std::min(run, zw + kZwRecharge * dt);
            break;
        case ValvePosition::Lap:
            return {};
        case ValvePosition::Service: {
            const double target = run - (0.5 + std::clamp(c.service, 0.0, 1.0) * (kFullService - 0.5));
            zw = zw > target ? std::max(target, zw - kZwService * dt) : std::min(target, zw + kZwRecharge * dt);
            break;
        }
        case ValvePosition::Emergency:
            zw = std::max(0.0, zw - 3.0 * dt);
            return {kEmergency, 0.0, false};
        }
        // Relay: the pipe follows ZW, fed from the main reservoir or vented to atmosphere.
        if (s.pipe < zw) return feed(kRelayFV4a, zw);
        return {kRelayFV4a, zw, false};
    }
    }
    return {};
}

void leakage(const AirBrakeDef& d, AirState& s, double dt) {
    if (d.mainTightness < 1.0 && d.mainVolume > 0.0) s.main = std::max(0.0, s.main * (1.0 - (1.0 - d.mainTightness) * dt));
    if (d.auxTightness < 1.0) s.aux = std::max(0.0, s.aux * (1.0 - (1.0 - d.auxTightness) * dt));
    if (d.cylinderTightness < 1.0) {
        s.cylinder = std::max(0.0, s.cylinder * (1.0 - (1.0 - d.cylinderTightness) * dt));
        s.independent = std::max(0.0, s.independent * (1.0 - (1.0 - d.cylinderTightness) * dt));
    }
}

void compressorAndIndependent(const AirBrakeDef& d, AirState& s, const AirControls& c, double dt) {
    leakage(d, s, dt);
    if (d.mainVolume > 0.0 && d.compressorRate > 0.0) {
        if (s.main < d.governorOn) s.compressorOn = true;
        if (s.main >= d.governorOff) s.compressorOn = false;
        if (s.compressorOn) s.main += d.compressorRate * s.compressorFactor * dt / d.mainVolume; // free air at 1 bar abs
    }
    if (d.independentBrake && d.mainVolume > 0.0) {
        const double target = std::clamp(c.independent, 0.0, 1.0) * d.maxCylinder;
        const double v = d.cylinderVolume;
        if (s.independent < target && s.main > s.independent) {
            exchange(s.main, d.mainVolume, s.independent, v, 3.0 * v / 2.0, dt, (target - s.independent) * v);
        } else if (s.independent > target + 0.02) {
            ventTo(s.independent, v, target, 2.3 * v / 4.0, dt);
        }
    }
}

void distributor(const AirBrakeDef& d, AirState& s, double pipeVolume, bool releaser, double dt) {
    const double vc = d.cylinderVolume, va = d.auxVolume;
    const double cApply = 3.0 * vc / d.applyTime;
    const double cRelease = 2.3 * vc / d.releaseTime;
    switch (d.distributor) {
    case Distributor::None:
        return;
    case Distributor::OerlikonESt: {
        // Control reservoir holds the reference; slow pipe drops (leaks, overcharge removal) are followed.
        // The releaser vents ZS down to the pipe pressure: no drop seen -> the cylinder releases.
        if (releaser) ventTo(s.control, d.controlVolume, s.pipe, kReleaser, dt);
        if (s.pipe > s.control) {
            exchange(s.pipe, pipeVolume, s.control, d.controlVolume, kControlCharge, dt);
        } else if (s.control - s.pipe < kEStSensitivity) {
            s.control = std::max(s.pipe, s.control - kEStFollow * dt);
        }
        const double drop = s.control - s.pipe;
        const double target = drop > kEStSensitivity ? std::min(d.maxCylinder, drop * d.maxCylinder / kFullService) : 0.0;
        if (target > 0.0 && !s.applying) {
            // Quick service (przyspieszacz): a local gulp of pipe air speeds the signal along the train.
            s.applying = true;
            const double q = std::min(kQuickService, s.pipe) * pipeVolume;
            s.pipe -= q / pipeVolume;
            s.cylinder += q / vc;
        }
        if (target <= 0.0 && s.cylinder < 0.05) s.applying = false;
        if (s.cylinder < target) {
            exchange(s.aux, va, s.cylinder, vc, cApply, dt, (target - s.cylinder) * vc);
        } else if (s.cylinder > target + 0.02) {
            ventTo(s.cylinder, vc, target, cRelease, dt); // graduated release
        }
        if (s.pipe > s.aux) exchange(s.pipe, pipeVolume, s.aux, va, kAuxCharge, dt);
        return;
    }
    case Distributor::WestinghouseTriple:
        if (releaser) {
            // Bleed valve: ZP vented down to the pipe pressure, the triple goes to release and
            // empties the cylinder; it will not reapply until the pipe drops again.
            s.applying = false;
            ventTo(s.aux, va, s.pipe, kReleaser * va / d.controlVolume, dt);
            ventTo(s.cylinder, vc, 0.0, cRelease, dt);
            return;
        }
        if (s.pipe < s.aux - kTripleApply) s.applying = true;
        if (s.pipe > s.aux + kTripleRelease) s.applying = false;
        if (s.applying) {
            // Application until ZP has fallen to pipe pressure (lap).
            if (s.aux > s.pipe) exchange(s.aux, va, s.cylinder, vc, cApply, dt, (s.aux - s.pipe) * va);
        } else {
            ventTo(s.cylinder, vc, 0.0, cRelease, dt); // direct release: all or nothing
            if (s.pipe > s.aux) exchange(s.pipe, pipeVolume, s.aux, va, kAuxCharge, dt);
        }
        return;
    }
}
} // namespace

AirState chargedAir(const AirBrakeDef& def, double runningPressure) {
    AirState s;
    s.pipe = runningPressure;
    if (def.distributor != Distributor::None) {
        s.aux = runningPressure;
        s.control = runningPressure;
    }
    if (def.mainVolume > 0.0) s.main = def.governorOff;
    s.equalizing = runningPressure;
    return s;
}

void stepAirBrakes(std::span<AirVehicle> vehicles, const AirControls& controls, double dt,
                   std::vector<double>& scratch) {
    const std::size_t n = vehicles.size();
    if (n == 0) return;
    std::size_t cab = n;
    for (std::size_t i = 0; i < n; ++i) {
        if (vehicles[i].cab && vehicles[i].def->driverValve != DriverValve::None) {
            cab = i;
            break;
        }
    }
    scratch.assign(6 * n, 0.0);
    double* vol = scratch.data();
    double* diag = vol + n;
    double* rhs = diag + n;
    double* cp = rhs + n;
    double* g = cp + n;
    double* t = g + n;
    for (std::size_t i = 0; i < n; ++i) {
        vol[i] = std::max(1.0, vehicles[i].def->pipePerMeter * vehicles[i].length);
    }

    const double h = dt / kSubsteps;
    for (int sub = 0; sub < kSubsteps; ++sub) {
        Port cabPort;
        for (std::size_t i = 0; i < n; ++i) {
            const AirBrakeDef& d = *vehicles[i].def;
            AirState& s = *vehicles[i].state;
            compressorAndIndependent(d, s, vehicles[i].cab ? controls : AirControls{}, h);
            distributor(d, s, vol[i], vehicles[i].cab && controls.releaser, h);
            Port port = i == cab ? driversValve(d, s, controls, h) : Port{};
            if (i == cab) cabPort = port;
            // Leakage to atmosphere merged into the same implicit connection.
            const double gl = d.leak + (1.0 - d.pipeTightness) * vol[i] + kOpenCock * ((vehicles[i].ventFront ? 1 : 0) + (vehicles[i].ventRear ? 1 : 0));
            g[i] = port.g + gl;
            t[i] = g[i] > 0.0 ? port.g * port.target / g[i] : 0.0;
        }
        // Implicit pipe: V_i p'_i = V_i p_i + h [ sum c (p'_j - p'_i) + g_i (t_i - p'_i) ].
        for (std::size_t i = 0; i < n; ++i) {
            const double cl = i > 0 && vehicles[i - 1].hoseToNext ? kHose : 0.0;
            const double cr = i + 1 < n && vehicles[i].hoseToNext ? kHose : 0.0;
            diag[i] = vol[i] + h * (cl + cr + g[i]);
            rhs[i] = vol[i] * vehicles[i].state->pipe + h * g[i] * t[i];
        }
        for (std::size_t i = 0; i < n; ++i) {
            const double lower = i > 0 && vehicles[i - 1].hoseToNext ? -h * kHose : 0.0;
            const double upper = i + 1 < n && vehicles[i].hoseToNext ? -h * kHose : 0.0;
            const double denom = diag[i] - (i > 0 ? lower * cp[i - 1] : 0.0);
            cp[i] = upper / denom;
            rhs[i] = (rhs[i] - (i > 0 ? lower * rhs[i - 1] : 0.0)) / denom;
        }
        for (std::size_t i = n; i-- > 0;) {
            double p = rhs[i];
            if (i + 1 < n) p -= cp[i] * vehicles[i + 1].state->pipe;
            vehicles[i].state->pipe = std::max(0.0, p);
        }
        // Air fed into the pipe came out of the cab's main reservoir.
        if (cab < n && cabPort.fromMain) {
            AirState& s = *vehicles[cab].state;
            const double q = h * cabPort.g * std::max(0.0, cabPort.target - s.pipe);
            s.main = std::max(0.0, s.main - q / vehicles[cab].def->mainVolume);
        }
    }
}

} // namespace te::dyn
