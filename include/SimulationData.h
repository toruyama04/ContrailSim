#ifndef FLUIDSOLVER_INCLUDE_SIMULATIONDATA_H_
#define FLUIDSOLVER_INCLUDE_SIMULATIONDATA_H_

#include <cstddef>
#include <cstdint>
#include <cmath>
#include <vector>
#include <numbers>

namespace FluidSolver {

enum class ParticleState : std::uint32_t {
	Unactivated = 0,
	Jetphase = 1,       // Jet phase, lasts ~5s
	Vortexphase = 2,    // Vortex phase and checks, lasts ~15s
	MaturePlume = 3,    // Dissipation, Diffusion phase, lasts the rest of simulation time
	Extinguished = 4
};

struct Particle {
	double lon = 0.0;
	double lat = 0.0;
	double alt = 0.0;
	double releaseT = 0.0;
	double aliveT = 0.0;
	double icedensity = 0.0; // Normalized visual intensity, not physical ice density.
	ParticleState state = ParticleState::Unactivated;
};

inline constexpr std::size_t waypointNum = 100000;

struct SimulationParameters {
	double ff = 0.6694; // (kg/s) both engines
	double cruiseV = 230.13; // (m/s)
	double ei_H2O = 1.24; // (kg/kg)
	double ei_nvPM = 117500360660934.67; // (#/kg)
	double lhv = 43.0e6; // (J/kg)
	double eta = 0.3;
	double wingspan = 35.8; // (m)

	double cruiseT = 216.65; // (K)
	double cruiseP = 22632.0; // (Pa)
	double rh_i = 110.0; // (%)

	double cruiseTime = 22793.29; // (s)
	double cruiseAlt = 11.0; // (km)
	double originLat = 51.4775; // (degrees
	double originLon = -0.461389;
	double destinationLat = 42.36056;
	double destinationLon = -71.006389;
	double earthR = 6371000.0; // (m)
	double cp = 1004; // (J/kg * K)
	double epsilon = 0.622; // (R_d / R_v)

	// Finding Schmidt Appleman Criteria
	// mixing line gradient
	// G = (EI_H2O * c_p * p_amb) / (epsilon * q * (1 - eta))
	double g = (ei_H2O * cp * cruiseP) / (epsilon * lhv * (1 - eta));

	// Gierens 2021 approximation for T_LM
	// T_LM = 226.69 + 9.43 * ln(G - 0.053) + 0.72 * (ln(G - 0.053))^2 (Pa/K)
	double log_g = std::log(g - 0.053);
	double t_lm = 226.69 + 9.43 * log_g + 0.72 * log_g * log_g;
	
	// finding partial pressure of water vapour through saturation vapour pressure w.r.t ice
	// find e_s,i = 611.2 * exp(((22.46 * T) - 6134.9) / (T - 0.53))
	double e_si = 611.2 * std::exp(((22.46 * cruiseT) - 6134.9) / (cruiseT - 0.53));
	// find p_H2O = (RH_i / 100) * e_s,i
	double p_H2O = (rh_i / 100) * e_si;

	// finding saturation vapour pressure w.r.t liquid water
	// find e_s,w = 611.2 * exp(((17.62 * T(t_m) - 4812.9) / (T(t_m) - 30.03))
	double e_sw = 611.2 * std::exp(((17.62 * t_lm) - 4812.9) / (t_lm - 30.03));
	
	// finding schmidt-appleman criteria 
	// T_LC = T_LM - (e_s,w - p_H2O) / G
	double t_lc = t_lm - ((e_sw - p_H2O) / g);
	// T_SAC = T_amb - T_LC
	double t_SAC = cruiseT - t_lc; // assume the ambient air isn’t already saturated over liquid water

	// activation based on Brauer 2021
	// f_a = -0.661 * exp(t_SAC) + 1 proportion of soot that turns to ice
	double f_a = -0.661 * std::exp(t_SAC) + 1;

	// taking reference values and eq from Lottermoser & Unterstrasser (2025) for proportion ice surviving vortex regime
	// from L&U, assuming intermediate plume area
	double vortexSeparation = std::numbers::pi / 4.0 * wingspan;
	double plumeRadius = 0.4 * vortexSeparation + 1.5;
	double plumeArea = 2.0 * std::numbers::pi * plumeRadius * plumeRadius; // 2*pi*r^2
	double fuelPerM = ff / cruiseV;
	double waterPerM = fuelPerM * ei_H2O;
	double rhoEmit = waterPerM / plumeArea;
	double icePerM = fuelPerM * ei_nvPM * f_a;
	double n0 = icePerM / plumeArea;

	// assuming RH_i > 100%, assuming reference value of N_BV, assuming initial vortex circulation, assuming n0_ref....
	double z_atm = 607.46 * std::pow(((rh_i / 100) - 1), 0.897) * std::pow(cruiseT / 205, 2.225);
	double t_205 = cruiseT - 205;
	double z_emit = 1106.6 * std::pow(rhoEmit / 1e-5, 0.678 + 0.0116 * t_205) * std::exp(-(0.0807 + 0.000428 * t_205) * t_205);
	double z_desc = std::sqrt((8 * (10 * wingspan - 70)) / (std::numbers::pi * 0.0115));
	double n0_ref = 1.287e9;
	double z_delta = std::pow(n0_ref / n0, 0.16) * (1.27 * z_atm + 0.42 * z_emit) - 0.49 * z_desc;

	// f_ns = proportion of ice that survived vortex sinking
	double f_ns = 0.42 + (1.31 / std::numbers::pi) * std::atan(-1 + (z_delta / 100));

	double m_fuel = 15257.77; // (kg)
	double fuel_per_p = m_fuel / (waypointNum * 2 + 2);
	double soot_per_p = fuel_per_p * ei_nvPM;

	// N_ICE = m_fuel_per_particle * EI_nvpm,# * f_a * f_ns
	double n_ice = soot_per_p * f_a; // we assume all soot can turn into ice, this is ice per superparticle
};

inline const SimulationParameters simParam;

// Holds the data to pass between the simulation and renderthread
class FluidSimulationData {

public:
	struct latlon {
		latlon(double lat, double lon) : lat{ lat }, lon{ lon } {}

		double lat;
		double lon;
	};

	void setupSimData();
	std::vector<latlon> calcWaypoints(latlon start, latlon end, const std::vector<double>& fractions);
	latlon calcRouteCenter(latlon start, latlon end, double fraction);
	double deg2rad(double degrees) const;

private:

	latlon origin_ = latlon(simParam.originLat, simParam.originLon);
	latlon destination_ = latlon(simParam.destinationLat, simParam.destinationLon);

	// we essentially use the waypoints as the positions of the superparticles
	std::vector<latlon> particle_latlon_;
};


} // namespace FLUIDSOLVER_INCLUDE_SIMULATIONDATA_H_

#endif // FLUIDSOLVER_INCLUDE_SIMULATIONDATA_H_