#include "Application.h"
#include "Constants.h"

#include <SDL3/SDL.h>
#include <SDL3/SDL_vulkan.h>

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
		throw std::runtime_error(std::string("SDL_SetAppMetadata Error: ") + SDL_GetError());
	}

	if (!SDL_Init(SDL_INIT_VIDEO)) {
		throw std::runtime_error(std::string("SDL_Init Error: ") + SDL_GetError());
	}

	if (!SDL_Vulkan_LoadLibrary(NULL)) {
		throw std::runtime_error(std::string("SDL_Vulkan_LoadLibrary Error: ") + SDL_GetError());
	}

	this->window_ = SDL_CreateWindow("FluidSolver", FluidConstants::WINDOW_WIDTH, 
									 FluidConstants::WINDOW_HEIGHT, SDL_WINDOW_RESIZABLE | SDL_WINDOW_VULKAN);
	if (this->window_ == NULL) {
		throw std::runtime_error(std::string("SDL_CreateWindow Error: ") + SDL_GetError());
	}


}

void Application::MainLoop() {
	bool quit = false;

	while (!quit) {
		SDL_Event event;
		while (SDL_PollEvent(&event)) {
			if (event.type == SDL_EVENT_QUIT) {
				quit = true;
			}
			//TODO: window resizing
		}
	}
}

void Application::Cleanup() {
	SDL_DestroyWindow(window_);
	SDL_Quit();
}

} // namespace Application
