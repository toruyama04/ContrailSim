#include "Application.h"
#include "Constants.h"

#include <SDL3/SDL.h>
#include <SDL3/SDL_vulkan.h>
#include <imgui.h>
#include <imgui_impl_sdl3.h>

namespace FluidApplication {

void Application::Run() {
	try {
		Setup();
		MainLoop();
	}
	catch (...) {
		Cleanup();
		throw;
	}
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

	this->window_ = SDL_CreateWindow("FluidSolver", FluidConstants::WINDOW_WIDTH, FluidConstants::WINDOW_HEIGHT, SDL_WINDOW_RESIZABLE | SDL_WINDOW_VULKAN);
	if (this->window_ == NULL) {
		throw std::runtime_error(std::string("SDL_CreateWindow Error: ") + SDL_GetError());
	}

	// Initialise renderer and start solverthread
	renderer_.Initialise(window_);
	solverthread_.Start();
}

void Application::MainLoop() {
	bool quit = false;

	while (!quit) {
		SDL_Event event;
		while (SDL_PollEvent(&event)) {
			ImGui_ImplSDL3_ProcessEvent(&event);
			if (event.type == SDL_EVENT_QUIT) { // quitting?
				quit = true;
			}
			else if (event.type == SDL_EVENT_KEY_DOWN) {
				if (event.key.repeat || ImGui::GetIO().WantCaptureKeyboard) {
					continue;
				}
				switch (event.key.key) {
				case SDLK_1:
					renderer_.SetCameraPreset(1);
					break;
				case SDLK_2:
					renderer_.SetCameraPreset(2);
					break;
				case SDLK_SPACE:
					solverthread_.ToggleRunning();
					break;
				case SDLK_F:
					solverthread_.ToggleFastMode();
					break;
				}
			}
			else if (event.type == SDL_EVENT_MOUSE_WHEEL && !ImGui::GetIO().WantCaptureMouse) {
				renderer_.ZoomCamera(event.wheel.y);
			}
			else if (event.type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED ||
				event.type == SDL_EVENT_WINDOW_MINIMIZED || event.type == SDL_EVENT_WINDOW_RESTORED) {
				renderer_.RequestResize();
			}
		}
		renderer_.RenderFrame(*solverthread_.GetLatestParticleSnapshot(), solverthread_.GetSimulationTime());
	}
}

void Application::Cleanup() {
	solverthread_.Stop();
	renderer_.Cleanup();
	if (window_ != nullptr) {
		SDL_DestroyWindow(window_);
		window_ = nullptr;
	}
	SDL_Quit();
}

} // namespace Application
