
#include "Solver.h"

namespace FluidSolver {

void Solver::Step(std::chrono::duration<double> dt) noexcept {
	simTimeSeconds_.fetch_add(dt.count(), std::memory_order_relaxed); // adds dt to atomic sim_time
}

double Solver::GetSimulationTime() const noexcept {
	return simTimeSeconds_.load(std::memory_order_relaxed);
}

} // namespace FluidSolver