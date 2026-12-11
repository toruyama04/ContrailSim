#ifndef FLUIDSOLVER_INCLUDE_SIMULATIONDATA_H_
#define FLUIDSOLVER_INCLUDE_SIMULATIONDATA_H_

#include <cstddef>
#include <cstdint>
#include <cmath>
#include <algorithm>
#include <vector>
#include <numbers>
#include <netcdf>
#include <stdexcept>
#include <string>

namespace FluidSolver {

	enum class ParticleState : std::uint32_t {
		Unactivated = 0,
		Jetphase = 1,       // Jet phase
		Vortexphase = 2,    // Vortex phase and checks
		MaturePlume = 3,    // Lastas until extinguishment
		Extinguished = 4
	};

	// Represents a SuperParticle!
	struct Particle {
		double lon = 0.0;             // (degrees)
		double lat = 0.0;
		double alt = 0.0;             // (km)
		double releaseT = 0.0;        // (s)
		double aliveT = 0.0;          // (s)
		double iceRadius = 0.0;       // (m)
		double iceDensity = 0.0;      // (kg/m^3)
		double parcelVolume = 0.0;    // (m^3)
		double visualIntensity = 0.0; // normalised
		double iceCount = 0.0;
		double f_a = 0.0;
		double f_a_and_ns = 0.0;
		bool reachedMature = false;
		ParticleState state = ParticleState::Unactivated;
	};

	inline constexpr std::size_t waypointNum = 100000; // each waypoint will have 2 superparticles on either side

	struct AtmosphereData {
		float temp;  // (K)
		float press; // (Pa)
		float rh_i;  // (%)
		float windU; // (m/s)
		float windV; // (m/s)
	};

	struct WaypointData {
		double lat;
		double lon;
		double releaseT;
		std::vector<AtmosphereData> data;
	};

	struct SimulationParameters {
		double ff = 0.6694;                  // (kg/s) both engines
		double cruiseV = 230.13;             // (m/s)
		double ei_H2O = 1.24;                // (kg/kg)
		double ei_nvPM = 117500360660934.67; // (#/kg)
		double lhv = 43.0e6;                 // (J/kg)
		double eta = 0.3;
		double wingspan = 35.8;              // (m)

		double cruise_temp = 216.65;         // (K)
		double cruise_press = 22632.0;       // (Pa)
		double rh_i = 110.0;                 // (%)

		double cruiseTime = 22793.29;        // (s)
		double cruiseAlt = 11.0;             // (km)
		double originLat = 51.4775;          // (degrees)
		double originLon = -0.461389;
		double destinationLat = 42.36056;
		double destinationLon = -71.006389;
		double earthR = 6371000.0;           // (m)
		double cp = 1004.0;                  // (J/kg * K)
		double epsilon = 0.622;              // (R_d / R_v) dry-air/water-vapour gas-constant ratio

		double airDensity = 0.364;           // (kg/m^3) p_amb / R_d * T
		double mu = 1.42e-5;                 // (Pa * s) Sutherlands law
		double grav = 9.81;                  // (m/s^2)
		double iceDensity = 917.0;           // (kg/m^3)

		/*
		// Finding Schmidt Appleman Criteria for mixing line gradient (Pa/K)
		double g = (ei_H2O * cp * cruise_press) / (epsilon * lhv * (1 - eta));

		// Gierens 2021 approximation for T_LM - temp where mixing line is tangent to liquid sat (K)
		double log_g = std::log(g - 0.053);
		double t_lm = 226.69 + 9.43 * log_g + 0.72 * log_g * log_g;

		// finding saturation vapour pressure w.r.t ice (Pa)
		double e_si = 611.2 * std::exp(((22.46 * cruise_temp) - 6134.9) / (cruise_temp - 0.53));

		// find water vapour partial pressure (Pa)
		double p_H2O = (rh_i / 100) * e_si;

		// finding saturation vapour pressure w.r.t liquid water (Pa)
		double e_sw = 611.2 * std::exp(((17.62 * t_lm) - 4812.9) / (t_lm - 30.03));

		// tangent line threshold holding p_H2O fixed (K)
		double t_lc = t_lm - ((e_sw - p_H2O) / g);
		// Delta T_SAC is the Schmidt-Appleman criteria (K)
		double t_SAC = cruise_temp - t_lc; // assume the ambient air isn’t already saturated over liquid water

		// activation based on Brauer 2021, proportion of soot that turns to ice
		double f_a = -0.661 * std::exp(t_SAC) + 1;

		*/
		// taking reference values and eq from Lottermoser & Unterstrasser (2025) for proportion ice surviving vortex regime
		// from L&U, assuming intermediate plume area
		double vortexSeparation = std::numbers::pi / 4.0 * wingspan;
		double plumeRadius = 0.4 * vortexSeparation + 1.5;  // (m)
		double plumeWidth = 2.0 * plumeRadius;              // (m)
		double plumeArea = 2.0 * std::numbers::pi * plumeRadius * plumeRadius; // (m^2)
		//double fuelPerM = ff / cruiseV;             // (kg/m)
		//double waterPerM = fuelPerM * ei_H2O;       // (kg/m)
		// double rhoEmit = waterPerM / plumeArea;     // (kg/m^3)
		// double icePerM = fuelPerM * ei_nvPM * f_a;  // (#/m)
		// double n0 = icePerM / plumeArea;            // (#/m^3)

		// assuming RH_i > 100%, assuming reference value of N_BV, assuming initial vortex circulation, assuming n0_ref....
		// double z_atm = 607.46 * std::pow(((rh_i / 100) - 1), 0.897) * std::pow(cruise_temp / 205, 2.225);
		// double t_205 = cruise_temp - 205;
		// double z_emit = 1106.6 * std::pow(rhoEmit / 1e-5, 0.678 + 0.0116 * t_205) * std::exp(-(0.0807 + 0.000428 * t_205) * t_205);
		// double z_desc = std::sqrt((8 * (10 * wingspan - 70)) / (std::numbers::pi * 0.0115));
		// double n0_ref = 1.287e9;
		// double z_delta = std::pow(n0_ref / n0, 0.16) * (1.27 * z_atm + 0.42 * z_emit) - 0.49 * z_desc;

		// f_ns = proportion of ice that survived vortex sinking
		// double f_ns = 0.42 + (1.31 / std::numbers::pi) * std::atan(-1 + (z_delta / 100));

		// double m_fuel = 15257.77; // (kg)
		// double fuel_per_p = m_fuel / (waypointNum * 2 + 2); //(kg)
		// double soot_per_p = fuel_per_p * ei_nvPM;

		// double n_ice = soot_per_p * f_a; // Ice crystals per superparticle before vortex survival.

		// contrail evolution parameters
		// double rho_vsat = e_si / (461.5 * cruise_temp); // (kg/m^3)
		// double supersaturation = std::max(0.0, rh_i / 100.0 - 1.0); // Growth only.
		double initIceRadius = 1.0e-6; // (m)
		double spreading_t = 40.0;     // (s)
		double parcel_l = cruiseV * cruiseTime / waypointNum;
		double parcel_v = plumeArea * parcel_l; // (m^3)
		// double matureIceCount = n0 * f_ns * parcel_v;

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
		auto routeSampler(latlon start, latlon end);
		void loadCDF(const std::string& path);

		std::vector<int> timings;
		std::vector<WaypointData> waypoints;
		double sampleSeconds = 120.0; // data is in increments of 2mins so round to that time

	private:
		latlon origin_ = latlon(simParam.originLat, simParam.originLon);
		latlon destination_ = latlon(simParam.destinationLat, simParam.destinationLon);

		std::vector<latlon> particle_latlon_;
	};


} // namespace FLUIDSOLVER_INCLUDE_SIMULATIONDATA_H_

#endif // FLUIDSOLVER_INCLUDE_SIMULATIONDATA_H_