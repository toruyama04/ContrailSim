#ifndef FLUIDSOLVER_INCLUDE_SIMULATIONDATA_H_
#define FLUIDSOLVER_INCLUDE_SIMULATIONDATA_H_

#include <cstddef>
#include <cstdint>
#include <cmath>
#include <vector>

namespace FluidSolver {

enum class ParticleState : std::uint32_t {
	Unreleased = 0,
	Released = 1,
	Activated = 2,
	VortexSurvived = 3,
	MaturePlume = 4,
	Extinguished = 5
};

struct Particle {
	double lon = 0.0;
	double lat = 0.0;
	double alt = 0.0;
	double releaseT = 0.0;
	ParticleState state = ParticleState::Unreleased;
};

struct ParticlePosition {
	double longitudeDegrees;
	double latitudeDegrees;
	double altitudeKm;
	ParticleState state;
};

struct SimulationParameters {
	double ff = 0.6694; // (kg/s)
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
	// G = (EI_H2O * c_p * p_amb) / (epsilon * q * (1 - eta))
	double g = (ei_H2O * cp * cruiseP) / (epsilon * lhv * (1 - eta));

	// T_LM = 226.69 + 9.43 * ln(G - 0.053) + 0.72 * (ln(G - 0.053))^2 (Pa/K)
	double log_g = std::log(g - 0.053);
	double t_lm = 226.69 + 9.43 * log_g + 0.72 * log_g * log_g;
	
	// find e_s,i = 611.2 * exp(((22.46 * T) - 6134.9) / (T - 0.53))
	double e_si = 611.2 * std::exp(((22.46 * cruiseT) - 6134.9) / (cruiseT - 0.53));
	// find p_H2O = (RH_i / 100) * e_s,i
	double p_H2O = (rh_i / 100) * e_si;

	// find e_s,w = 611.2 * exp(((17.62 * T(t_m) - 4812.9) / (T(t_m) - 30.03))
	double e_sw = 611.2 * std::exp(((17.62 * t_lm) - 4812.9) / (t_lm - 30.03));
	
	// T_LC = T_LM - (e_s,w - p_H2O) / G
	double t_lc = t_lm - ((e_sw - p_H2O) / g);
	// T_SAC = T_amb - T_LC
	double t_SAC = cruiseT - t_lc;
};

inline const SimulationParameters simParam;
inline constexpr std::size_t waypointNum = 100000;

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

	std::vector<latlon> waypoints_;
};


} // namespace FLUIDSOLVER_INCLUDE_SIMULATIONDATA_H_

#endif // FLUIDSOLVER_INCLUDE_SIMULATIONDATA_H_