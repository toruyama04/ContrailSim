#pragma once

#include "Renderer.h"

#include <SDL3/SDL.h>

namespace FluidRenderThread {

class RenderThread {
public:

	void Initialise(SDL_Window* window);
	void RenderLoop();


private:
	FluidRenderer::Renderer renderer_;

};


} // namespace RenderThread
