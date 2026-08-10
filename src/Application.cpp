#include "Application.h"
#include "Constants.h"

#include <SDL3/SDL.h>

namespace FluidApplication {


Application::Application() {
	// set number of threads in openmp
}

void Application::Run() {
	Setup();
	MainLoop();
	Cleanup();
}

// Initialises project metadata, SDL, and an SDL window
// Also responsible for Initialising render and solver threads
void Application::Setup() {
	
	if (!SDL_SetAppMetadata("Fluid Solver", NULL, NULL)) {
		SDL_LogError(SDL_LOG_CATEGORY_ERROR, "SDL_SetAppMetadata Error: %s\n", SDL_GetError());
		throw std::runtime_error(std::string("SDL_SetAppMetadata Error: ") + SDL_GetError());
	}

	if (!SDL_Init(SDL_INIT_VIDEO)) {
		SDL_LogError(SDL_LOG_CATEGORY_ERROR, "SDL_Init Error: %s\n", SDL_GetError());
		throw std::runtime_error(std::string("SDL_Init Error: ") + SDL_GetError());
	}

	this->window_ = SDL_CreateWindow("FluidSolver", FluidConstants::WINDOW_WIDTH, 
									 FluidConstants::WINDOW_HEIGHT, SDL_WINDOW_RESIZABLE | SDL_WINDOW_VULKAN);
	if (this->window_ == NULL) {
		SDL_LogError(SDL_LOG_CATEGORY_ERROR, "SDL_CreateWindow Error: %s\n", SDL_GetError());
		throw std::runtime_error(std::string("SDL_CreateWindow Error: ") + SDL_GetError());
	}


}

void Application::MainLoop() {

	this->Cleanup();
}

void Application::Cleanup() {
	SDL_DestroyWindow(window_);
	SDL_Quit();
}

} // namespace Application
