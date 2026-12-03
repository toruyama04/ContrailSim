#ifndef FLUIDSOLVER_INCLUDE_FLUIDSOLVER_H_
#define FLUIDSOLVER_INCLUDE_FLUIDSOLVER_H_

#include <atomic>
#include <chrono>
#include <memory>
#include <vector>

#include "SimulationData.h"

namespace FluidSolver {

class Solver {
public:
	Solver();
	void Step(std::chrono::duration<double> deltaTime);
	double GetSimulationTime() const noexcept;
	std::shared_ptr<const std::vector<ParticlePosition>> GetLatestParticleSnapshot() const noexcept;

private:
	void PublishParticleSnapshot();

	std::atomic<double> simTimeSeconds_{ 0.0 };
	std::vector<Particle> particles_;
	std::atomic<std::shared_ptr<const std::vector<ParticlePosition>>> latestParticleSnapshot_;
};


} // namespace FluidSolver



#endif // FLUIDSOLVER_INCLUDE_FLUIDSOLVER_H_