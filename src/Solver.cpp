#include "Solver.h"

#include "SimulationData.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace FluidSolver {

namespace {
	double spreadingFactor(std::size_t index) {
		std::uint32_t hash = static_cast<std::uint32_t>(index) + 0x9e3779b9u;
		hash = (hash ^ (hash >> 16)) * 0x85ebca6bu;
		hash = (hash ^ (hash >> 13)) * 0xc2b2ae35u;
		hash ^= hash >> 16;
		const double u = 2.0 * static_cast<double>(hash) / 4294967295.0 - 1.0;
		return 1.0 + simParam.spreadingPerturb * u;
	}
}

Solver::Solver() {
	FluidSimulationData route;
	std::vector<double> routeFractions;
	routeFractions.reserve(waypointNum + 1);

	for (std::size_t i = 0; i <= waypointNum; ++i) {
		routeFractions.push_back(static_cast<double>(i) / static_cast<double>(waypointNum));
	}

	const auto waypoints = route.calcWaypoints({ simParam.originLat, simParam.originLon }, { simParam.destinationLat, simParam.destinationLon },routeFractions);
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
	PublishParticleSnapshot();
}

void Solver::Step(std::chrono::duration<double> dt) {
	const double simulationTime = simT.fetch_add(dt.count(), std::memory_order_relaxed) + dt.count();

	if (simParam.t_SAC > 0) return; // shouldn't bother since no contrail will form, stay unactivated..

	constexpr double jetPhaseSeconds = 150.0;
	constexpr double vortexPhaseSeconds = 200;
	const double matureIntensity = simParam.f_a * simParam.f_ns;

	for (std::size_t index = 0; index < particles_.size(); ++index) {
		auto& p = particles_[index];
		if (p.state == ParticleState::Extinguished) {
			p.aliveT += dt.count();
			continue;
		}
		if (simulationTime < p.releaseT) {
			continue;
		}
		p.aliveT = simulationTime - p.releaseT;

		// we adjust visuals based on lifetime in each phase
		if (p.aliveT < jetPhaseSeconds) {
			p.state = ParticleState::Jetphase;
			p.visualIntensity = std::lerp(1.0, simParam.f_a, p.aliveT / jetPhaseSeconds);
		}
		else if (p.aliveT < jetPhaseSeconds + vortexPhaseSeconds) {
			p.state = ParticleState::Vortexphase;
			p.visualIntensity = std::lerp(simParam.f_a, matureIntensity,
				(p.aliveT - jetPhaseSeconds) / vortexPhaseSeconds);
		}
		else {
			if (p.state != ParticleState::MaturePlume) {
				p.iceRadius = simParam.initIceRadius;
				p.iceDensity = simParam.iceDensity;
				p.parcelVolume = simParam.parcel_v;
				if (simParam.matureIceCount > 0.0) {
					// eq for ice radius
					p.iceRadius = std::cbrt(std::pow(simParam.initIceRadius, 3) + 3.0 * simParam.supersaturation * simParam.rho_vsat * p.parcelVolume /
						(4.0 * std::numbers::pi * p.iceDensity * simParam.matureIceCount));
				}
			}
			p.state = ParticleState::MaturePlume;
			p.visualIntensity = matureIntensity;

			const double matureSeconds = std::max(0.0, std::min(dt.count(), p.aliveT - jetPhaseSeconds - vortexPhaseSeconds));

			if (simParam.matureIceCount > 0.0) {
				// use stokes theorem for settling
				const double settlingFactor = 2.0 * (p.iceDensity - simParam.airDensity) * simParam.grav / (9.0 * simParam.mu);
				const double previousSpeed = settlingFactor * p.iceRadius * p.iceRadius;

				// added a spreading factor to make it a little less uniform
				p.parcelVolume += (simParam.plumeWidth * simParam.parcel_l * previousSpeed + simParam.parcel_v / simParam.spreading_t * spreadingFactor(index)) * matureSeconds;
				p.iceRadius = std::cbrt(std::pow(simParam.initIceRadius, 3) + 3.0 * simParam.supersaturation * simParam.rho_vsat * p.parcelVolume / (4.0 * std::numbers::pi * p.iceDensity * simParam.matureIceCount));
				const double settlingSpeed = settlingFactor * p.iceRadius * p.iceRadius;
				p.alt -= (settlingSpeed / 1000.0) * matureSeconds;
			}
		}

	}
	PublishParticleSnapshot();
}

double Solver::GetSimulationTime() const noexcept {
	return simT.load(std::memory_order_relaxed);
}

std::shared_ptr<const std::vector<Particle>> Solver::GetLatestParticleSnapshot() const noexcept {
	return latestParticleSnapshot_.load(std::memory_order_acquire);
}

void Solver::PublishParticleSnapshot() {
	auto snapshot = std::make_shared<const std::vector<Particle>>(particles_);
	latestParticleSnapshot_.store(std::move(snapshot), std::memory_order_release);
}

} // namespace FluidSolver