#ifndef FLUIDSOLVER_INCLUDE_APPLICATION_H_
#define FLUIDSOLVER_INCLUDE_APPLICATION_H_

#include <iostream>

#include "RenderThread.h"
#include "SolverThread.h"


namespace FluidApplication {

class Application {
public:
	void Run();

private:
	void Setup();

	void MainLoop();

	void Cleanup();

	FluidRenderThread::RenderThread renderthread_;
	FluidSolverThread::SolverThread solverthread_;
};



} // namespace Application

#endif //  FLUIDSOLVER_INCLUDE_APPLICATION_H_
