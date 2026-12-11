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
		std::shared_ptr<const std::vector<Particle>> GetLatestParticleSnapshot() const noexcept;

		std::size_t getNetWarmed();
		std::size_t getParticleNum();
		double getParticleAlive(std::size_t i);

	private:
		void PublishParticleSnapshot();
		// void ExportParticlesCsv() const;
		std::size_t matureEntered_ = 0;
		FluidSimulationData simData;
		std::atomic<double> simT{ 0.0 };
		std::vector<Particle> particles_;
		std::atomic<std::shared_ptr<const std::vector<Particle>>> latestParticleSnapshot_;

	};


} // namespace FluidSolver



#endif // FLUIDSOLVER_INCLUDE_FLUIDSOLVER_H_