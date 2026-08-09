#ifndef FLUIDSOLVER_INCLUDE_SOLVERTHREAD_H_
#define FLUIDSOLVER_INCLUDE_SOLVERTHREAD_H_

#include "Solver.h"

namespace FluidSolverThread {

class SolverThread {
public:
	void SolverLoop();

	void Setup();

private:
	FluidSolver::Solver solver_;
};
}

#endif // FLUIDSOLVER_INCLUDE_SOLVERTHREAD_H_