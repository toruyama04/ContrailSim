#include "Solver.h"

#include "SimulationData.h"

#include <algorithm>
#include <cmath>
#include <utility>
#include <fstream>
#include <iomanip>
#include <limits>
#include <iostream>
#include <stdexcept>
#include <locale>
#include <string>

namespace FluidSolver {


	/* Used to generate data
	void Solver::ExportParticlesCsv() const {
		std::ofstream file;
		file.exceptions(std::ios::failbit | std::ios::badbit);
		file.open("particles.csv");
		file.imbue(std::locale::classic());

		file << "lat,lon,releaseTime\n";
		file << std::setprecision(std::numeric_limits<double>::max_digits10);

		for (const Particle& particle : particles_) {
			file << particle.lat << ',' << particle.lon << ',' << particle.releaseT << '\n';
		}

		file.close();
	}*/

	Solver::Solver() {
		std::vector<double> routeFractions;
		routeFractions.reserve(waypointNum + 1);

		for (std::size_t i = 0; i <= waypointNum; ++i) {
			routeFractions.push_back(static_cast<double>(i) / static_cast<double>(waypointNum));
		}

		const auto waypoints = simData.calcWaypoints({ simParam.originLat, simParam.originLon }, { simParam.destinationLat, simParam.destinationLon }, routeFractions);
		particles_.reserve(waypoints.size());

		for (std::size_t i = 0; i < waypoints.size(); ++i) {
			const double releaseTimeSeconds = routeFractions[i / 2] * simParam.cruiseTime;
			particles_.push_back({
				.lon = waypoints[i].lon,
				.lat = waypoints[i].lat,
				.alt = simParam.cruiseAlt,
				.releaseT = releaseTimeSeconds
				});
		} 
		// ExportParticlesCsv();
		const std::string path = std::string(FLUID_CDF_DATA) + "/2019-09-01-00-00-2mins.nc";
		simData.loadCDF(path);
		PublishParticleSnapshot();
	}

	void Solver::Step(std::chrono::duration<double> dt) { 
		const double simulationTime = simT.fetch_add(dt.count(), std::memory_order_relaxed) + dt.count();
		constexpr double jetPhaseSeconds = 150.0;
		constexpr double vortexPhaseSeconds = 200;

		for (std::size_t index = 0; index < particles_.size(); ++index) {
			auto& p = particles_[index];

			if (p.state == ParticleState::Extinguished) continue;
			if (simulationTime < p.releaseT) continue;
			p.aliveT = simulationTime - p.releaseT;

			constexpr double weatherLifetime = 6.5 * 3600.0;
			if (p.aliveT >= weatherLifetime) {
				p.state = ParticleState::Extinguished;
				continue;
			}

			p.aliveT = simulationTime - p.releaseT;
			const AtmosphereData& data = simData.waypoints.at(index).data.at(static_cast<std::size_t>(std::round(p.aliveT / simData.sampleSeconds)));

			const double advectSeconds = std::min(dt.count(), p.aliveT);
			const double radToDeg = 180.0 / std::numbers::pi;
			const double cosLat = std::cos(p.lat / radToDeg);
			p.lat += data.windV * advectSeconds / simParam.earthR * radToDeg;
			p.lon += data.windU * advectSeconds / (simParam.earthR * cosLat) * radToDeg;

			// we adjust visuals based on lifetime in each phase
			if (p.aliveT < jetPhaseSeconds) {
				if (p.state == ParticleState::Jetphase) {
					p.visualIntensity = std::lerp(1.0, p.f_a, p.aliveT / jetPhaseSeconds);
					continue;
				}
				// finding SAC
				const double g = (simParam.ei_H2O * simParam.cp * data.press) / (simParam.epsilon * simParam.lhv * (1 - simParam.eta));

				// Gierens 2021 approximation for T_LM - temp where mixing line is tangent to liquid sat (K)
				const double log_g = std::log(g - 0.053);
				const double t_lm = 226.69 + 9.43 * log_g + 0.72 * log_g * log_g;

				// finding saturation vapour pressure w.r.t ice (Pa)
				const double e_si = 611.2 * std::exp(((22.46 * data.temp) - 6134.9) / (data.temp - 0.53));

				// find water vapour partial pressure (Pa)
				const double p_H2O = (data.rh_i / 100) * e_si;

				// finding saturation vapour pressure w.r.t liquid water (Pa)
				const double e_sw = 611.2 * std::exp(((17.62 * t_lm) - 4812.9) / (t_lm - 30.03));

				// tangent line threshold holding p_H2O fixed (K)
				const double t_lc = t_lm - ((e_sw - p_H2O) / g);
				// Delta T_SAC is the Schmidt-Appleman criteria (K)
				const double t_SAC = data.temp - t_lc;

				if (t_SAC <= 0) {
					p.state = ParticleState::Jetphase;
					p.f_a = -0.661 * std::exp(t_SAC) + 1;
					p.visualIntensity = std::lerp(1.0, p.f_a, p.aliveT / jetPhaseSeconds);
					continue;
				}
				p.state = ParticleState::Extinguished;
			}
			else if (p.aliveT < jetPhaseSeconds + vortexPhaseSeconds) {
				if (p.state == ParticleState::Vortexphase) {
					p.visualIntensity = std::lerp(p.f_a, p.f_a_and_ns, (p.aliveT - jetPhaseSeconds) / vortexPhaseSeconds);
					continue;
				}

				// taking reference values and eq from Lottermoser & Unterstrasser (2025) for proportion ice surviving vortex regime
				// from L&U, assuming intermediate plume area
				double vortexSeparation = std::numbers::pi / 4.0 * simParam.wingspan;
				double plumeRadius = 0.4 * vortexSeparation + 1.5;  // (m)
				double plumeWidth = 2.0 * plumeRadius;              // (m)
				double plumeArea = 2.0 * std::numbers::pi * plumeRadius * plumeRadius; // (m^2)
				double fuelPerM = simParam.ff / simParam.cruiseV;     // (kg/m)
				double waterPerM = fuelPerM * simParam.ei_H2O;        // (kg/m)
				double rhoEmit = waterPerM / plumeArea;               // (kg/m^3)
				double icePerM = fuelPerM * simParam.ei_nvPM * p.f_a; // (#/m)
				double n0 = icePerM / plumeArea;                      // (#/m^3)

				// assuming RH_i > 100%, assuming reference value of N_BV, assuming initial vortex circulation, assuming n0_ref....
				const double supersatVortex = std::max(data.rh_i / 100.0 - 1.0, 0.0);
				double z_atm = 607.46 * std::pow(supersatVortex, 0.897) * std::pow(data.temp / 205, 2.225);
				double t_205 = data.temp - 205;
				double z_emit = 1106.6 * std::pow(rhoEmit / 1e-5, 0.678 + 0.0116 * t_205) * std::exp(-(0.0807 + 0.000428 * t_205) * t_205);
				double z_desc = std::sqrt((8 * (10 * simParam.wingspan - 70)) / (std::numbers::pi * 0.0115));
				double n0_ref = 1.287e9;
				double z_delta = std::pow(n0_ref / n0, 0.16) * (1.27 * z_atm + 0.42 * z_emit) - 0.49 * z_desc;

				// f_ns = proportion of ice that survived vortex sinking
				double f_ns = 0.42 + (1.31 / std::numbers::pi) * std::atan(-1 + (z_delta / 100));

				//double m_fuel = 15257.77; // (kg)
				//double fuel_per_p = m_fuel / (waypointNum * 2 + 2); //(kg)
				//double soot_per_p = fuel_per_p * simParam.ei_nvPM;
				p.state = ParticleState::Vortexphase;
				f_ns = std::clamp(f_ns, 0.0, 1.0);
				p.f_a_and_ns = p.f_a * f_ns;
				if (p.f_a_and_ns < 1e-3) { p.state = ParticleState::Extinguished; continue; }
				p.f_a_and_ns = p.f_a * f_ns;
				p.iceCount = (fuelPerM / 2.0) * simParam.ei_nvPM * p.f_a_and_ns * simParam.parcel_l;
				p.visualIntensity = std::lerp(p.f_a, p.f_a_and_ns, (p.aliveT - jetPhaseSeconds) / vortexPhaseSeconds);
			}
			else {
				const double e_si = 611.2 * std::exp(((22.46 * data.temp) - 6134.9) / (data.temp - 0.53));
				const double rho_vsat = e_si / (461.5 * data.temp);
				const double supersat = data.rh_i / 100.0 - 1.0;
				const double airDensity = data.press / (287.05 * data.temp);
				const double mu = 1.458e-6 * std::pow(data.temp, 1.5) / (data.temp + 110.4);

				if (p.state != ParticleState::MaturePlume) {
					p.state = ParticleState::MaturePlume;
					p.reachedMature = true;
					++matureEntered_;
					p.iceDensity = simParam.iceDensity;
					p.parcelVolume = simParam.parcel_v;
					p.iceRadius = simParam.initIceRadius;
				}
				const double matureSeconds = std::max(0.0, std::min(dt.count(), p.aliveT - jetPhaseSeconds - vortexPhaseSeconds));

				// use stokes theorem for settling
				const double settlingFactor = 2.0 * (p.iceDensity - airDensity) * simParam.grav / (9.0 * mu);
				const double speed = settlingFactor * p.iceRadius * p.iceRadius;
				// p.parcelVolume += (simParam.plumeWidth * simParam.parcel_l * speed + simParam.parcel_v / simParam.spreading_t) * matureSeconds;
				p.parcelVolume += (simParam.plumeWidth * simParam.parcel_l * speed) * matureSeconds;

				const double r3 = std::pow(simParam.initIceRadius, 3) + 3.0 * supersat * rho_vsat * p.parcelVolume / (4.0 * std::numbers::pi * p.iceDensity * p.iceCount);
				if (r3 <= 0.0) {
					p.state = ParticleState::Extinguished;
					continue;
				}
				p.iceRadius = std::cbrt(r3);
				const double r0 = simParam.initIceRadius;
				const double thickness = (p.iceRadius * p.iceRadius) / (r0 * r0) * (simParam.parcel_v / p.parcelVolume);
				p.visualIntensity = std::clamp(p.f_a_and_ns * thickness, 0.0, 1.0);
				p.alt -= (settlingFactor * p.iceRadius * p.iceRadius / 1000.0) * matureSeconds;
			}

		}
		if (simT.load())
		PublishParticleSnapshot();
	}

	double Solver::GetSimulationTime() const noexcept {
		return simT.load(std::memory_order_relaxed);
	}

	std::shared_ptr<const std::vector<Particle>> Solver::GetLatestParticleSnapshot() const noexcept {
		return latestParticleSnapshot_.load(std::memory_order_acquire);
	}

	std::size_t Solver::getNetWarmed()
	{
		return matureEntered_;
	}

	std::size_t Solver::getParticleNum()
	{	
		return particles_.size();
	}

	double Solver::getParticleAlive(std::size_t i)
	{
		return particles_[i].aliveT;
	}

	void Solver::PublishParticleSnapshot() {
		auto snapshot = std::make_shared<const std::vector<Particle>>(particles_);
		latestParticleSnapshot_.store(std::move(snapshot), std::memory_order_release);
	}

} // namespace FluidSolver