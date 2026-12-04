#include "Solver.h"

#include "SimulationData.h"

#include <cmath>
#include <utility>

namespace FluidSolver {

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
	const double simulationTime = simTimeSeconds_.fetch_add(dt.count(), std::memory_order_relaxed) + dt.count();

	if (simParam.t_SAC > 0) return; // shouldn't bother since no contrail will form, stay unactivated..

	constexpr double jetPhaseSeconds = 5.0;
	constexpr double vortexPhaseSeconds = 15.0;
	const double matureIntensity = simParam.f_a * simParam.f_ns;

	for (auto& particle : particles_) {
		if (particle.state == ParticleState::Extinguished) {
			particle.aliveT += dt.count();
			continue;
		}
		if (simulationTime < particle.releaseT) {
			continue;
		}

		particle.aliveT = simulationTime - particle.releaseT;
		// Interpolate normalized visual intensity by age, not physical ice density.
		if (particle.aliveT < jetPhaseSeconds) {
			particle.state = ParticleState::Jetphase;
			particle.icedensity = std::lerp(1.0, simParam.f_a, particle.aliveT / jetPhaseSeconds);
		}
		else if (particle.aliveT < jetPhaseSeconds + vortexPhaseSeconds) {
			particle.state = ParticleState::Vortexphase;
			particle.icedensity = std::lerp(simParam.f_a, matureIntensity,
				(particle.aliveT - jetPhaseSeconds) / vortexPhaseSeconds);
		}
		else {
			particle.state = ParticleState::MaturePlume;
			particle.icedensity = matureIntensity;
		}
	}
	PublishParticleSnapshot();
}

double Solver::GetSimulationTime() const noexcept {
	return simTimeSeconds_.load(std::memory_order_relaxed);
}

std::shared_ptr<const std::vector<Particle>> Solver::GetLatestParticleSnapshot() const noexcept {
	return latestParticleSnapshot_.load(std::memory_order_acquire);
}

void Solver::PublishParticleSnapshot() {
	auto snapshot = std::make_shared<const std::vector<Particle>>(particles_);
	latestParticleSnapshot_.store(std::move(snapshot), std::memory_order_release);
}

} // namespace FluidSolver