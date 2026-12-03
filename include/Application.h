#pragma once

#include <iostream>

#include <vulkan/vulkan_raii.hpp>
#include <SDL3/SDL.h>

#include "Renderer.h"
#include "SolverThread.h"


namespace FluidApplication {

class Application {
public:

	void Run();

private:
	void Setup();

	void MainLoop();

	void Cleanup();

	FluidRenderer::Renderer renderer_;
	FluidSolverThread::SolverThread solverthread_;
	SDL_Window* window_ = nullptr;
};



} // namespace Application

