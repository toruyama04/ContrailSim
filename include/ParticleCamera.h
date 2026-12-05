#pragma once

#include "SimulationData.h"

#include <utility>
#include <vector>

namespace FluidRenderer {

class ParticleCamera {
public:
	void Move(const std::vector<FluidSolver::Particle>& particles, bool later);
	void FollowNewest() noexcept;

	bool TargetIndex(const std::vector<FluidSolver::Particle>& particles, std::size_t& index) const;
	const FluidSolver::Particle * Target(const std::vector<FluidSolver::Particle>&particles) const;
	bool Rank(const std::vector<FluidSolver::Particle>&particles, std::pair<std::size_t, std::size_t>&rank) const;
	bool IsFollowingNewest() const noexcept { return followingNewest_; }

private:
	bool followingNewest_ = true;
	std::size_t selectedParticle_ = 0;
};

} // namespace FluidRenderer
