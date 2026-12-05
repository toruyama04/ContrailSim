#include "ParticleCamera.h"

#include <algorithm>

namespace FluidRenderer {

bool ParticleCamera::TargetIndex(const std::vector<FluidSolver::Particle>& particles, std::size_t& index) const {
	// if user is manually stepping through particles, choose that particle as index, avoid overflow
	if (!followingNewest_) {
		index = std::min(selectedParticle_, particles.size() - 1);
		return true;
	}
	// otherwise find most recently activated particle and set that as index, we step back 
	for (std::size_t i = particles.size(); i > 0; i -= 2) {
		if (particles[i - 1].state != FluidSolver::ParticleState::Unactivated && particles[i - 1].state != FluidSolver::ParticleState::Extinguished) {
			index = i - 1;
			return true;
		}
	}
	return false;
}

const FluidSolver::Particle * ParticleCamera::Target(const std::vector<FluidSolver::Particle>&particles) const {
	std::size_t index;
	return TargetIndex(particles, index) ? &particles[index] : nullptr;
}

bool ParticleCamera::Rank(const std::vector<FluidSolver::Particle>&particles, std::pair<std::size_t, std::size_t>&rank) const {
	std::size_t index;
	if (!TargetIndex(particles, index)) return false;
	rank = { index + 1, particles.size() };
	return true;
}

void ParticleCamera::Move(const std::vector<FluidSolver::Particle>& particles, bool later) {
	std::size_t index;
	if (!TargetIndex(particles, index)) {
		selectedParticle_ = 0;
	}
	else {
		constexpr std::size_t step = 150; // go left and right 100 particles (75)
		selectedParticle_ = later ? index + std::min(step, particles.size() - 1 - index) : index - std::min(step, index);
	}
	followingNewest_ = false;
}

void ParticleCamera::FollowNewest() noexcept {
	followingNewest_ = true;
}

} // namespace FluidRenderer
