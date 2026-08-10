#include "Renderer.h"

#include <SDL3/SDL.h>

namespace FluidRenderer {

void Renderer::Initialise(SDL_Window* window) {
	this->window_ = window;

}


} // namespace FluidRenderer