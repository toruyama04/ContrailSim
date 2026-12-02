#ifndef FLUIDSOLVER_INCLUDE_SOLVERTHREAD_H_
#define FLUIDSOLVER_INCLUDE_SOLVERTHREAD_H_

#include "Solver.h"

#include <stop_token>
#include <thread>

namespace FluidSolverThread {

class SolverThread {
public:

	void Start();
	void Stop();
	double GetSimulationTime() const noexcept;

private:
	void SolverLoop(std::stop_token stopToken);

	FluidSolver::Solver solver_;
	std::jthread worker_;
};
}

#endif // FLUIDSOLVER_INCLUDE_SOLVERTHREAD_H_