#ifndef FLUIDSOLVER_INCLUDE_SIMULATIONDATA_H_
#define FLUIDSOLVER_INCLUDE_SIMULATIONDATA_H_

#include <cstddef>
#include <cstdint>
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
	double ff = 0.6694;
	double cruiseV = 230.13;
	double ei_H2O = 1.24;
	double ei_nvPM = 117500360660934.67;
	double lhv = 43.0;
	double eta = 0.3;
	double wingspan = 35.8;

	double cruiseT = 216.65;
	double cruiseP = 22632.0;
	double rh_i = 110.0;

	double cruiseTime = 22793.29;
	double cruiseAlt = 11.0;
	double originLat = 51.4775;
	double originLon = -0.461389;
	double destinationLat = 42.36056;
	double destinationLon = -71.006389;
	double earthR = 6371000.0;
};

inline constexpr SimulationParameters simParam;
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