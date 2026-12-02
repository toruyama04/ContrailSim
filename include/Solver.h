#ifndef FLUIDSOLVER_INCLUDE_FLUIDSOLVER_H_
#define FLUIDSOLVER_INCLUDE_FLUIDSOLVER_H_

#include <atomic>
#include <chrono>

namespace FluidSolver {

class Solver {
public:
	void Step(std::chrono::duration<double> deltaTime) noexcept;
	double GetSimulationTime() const noexcept;

private:
	std::atomic<double> simTimeSeconds_{ 0.0 };
};


} // namespace FluidSolver



#endif // FLUIDSOLVER_INCLUDE_FLUIDSOLVER_H_