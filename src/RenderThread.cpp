#include "RenderThread.h"

#include <SDL3/SDL.h>

namespace FluidRenderThread {


void RenderThread::Initialise(SDL_Window* window) {
	renderer_.Initialise(window);
}

void RenderThread::RenderLoop() {
	renderer_.RenderFrame();
}

void RenderThread::Cleanup() {
	renderer_.Cleanup();
}

} // namespace RenderThread
