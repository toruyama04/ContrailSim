#pragma once

#include <iostream>

#include "RenderThread.h"
#include "SolverThread.h"


namespace FluidApplication {

class Application {
public:

	Application();

	void Run();

private:
	void Setup();

	void MainLoop();

	void Cleanup();

	FluidRenderThread::RenderThread renderthread_;
	FluidSolverThread::SolverThread solverthread_;
	SDL_Window* window_ = nullptr;
};



} // namespace Application

