#include "Solver.h"

#include "SimulationData.h"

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
	for (auto& particle : particles_) {
		if (particle.state == ParticleState::Unreleased && simulationTime >= particle.releaseT) {
			particle.state = ParticleState::Released;
		}

	}
	PublishParticleSnapshot();
}

double Solver::GetSimulationTime() const noexcept {
	return simTimeSeconds_.load(std::memory_order_relaxed);
}

std::shared_ptr<const std::vector<ParticlePosition>> Solver::GetLatestParticleSnapshot() const noexcept {
	return latestParticleSnapshot_.load(std::memory_order_acquire);
}

void Solver::PublishParticleSnapshot() {
	auto snapshot = std::make_shared<std::vector<ParticlePosition>>();
	snapshot->reserve(particles_.size());
	for (const auto& particle : particles_) {
		snapshot->push_back({
			particle.lon,
			particle.lat,
			particle.alt,
			particle.state
		});
	}
	latestParticleSnapshot_.store(std::move(snapshot), std::memory_order_release);
}

} // namespace FluidSolver