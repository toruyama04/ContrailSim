#ifndef FLUIDSOLVER_INCLUDE_SOLVERTHREAD_H_
#define FLUIDSOLVER_INCLUDE_SOLVERTHREAD_H_

#include "Solver.h"

#include <atomic>
#include <condition_variable>
#include <mutex>
#include <stop_token>
#include <thread>

namespace FluidSolverThread {

class SolverThread {
public:

	void Start();
	void Stop();
	void ToggleRunning() noexcept;
	bool IsRunning() const noexcept;
	void ToggleFastMode() noexcept;
	double GetSimulationTime() const noexcept;
	std::shared_ptr<const std::vector<FluidSolver::Particle>> GetLatestParticleSnapshot() const noexcept;

private:

	void SolverLoop(std::stop_token stopToken);


	FluidSolver::Solver solver_;
	std::jthread worker_;
	std::atomic<bool> running_{ false };
	std::atomic<bool> fastMode_{ false };
	std::mutex waitMutex_;
	std::condition_variable_any wakeCondition_;
};
}

#endif // FLUIDSOLVER_INCLUDE_SOLVERTHREAD_H_