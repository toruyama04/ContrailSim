#pragma once

namespace FluidRenderer {

class Renderer {

public:
	void Initialise(SDL_Window* window);

private:
	SDL_Window* window_ = nullptr;
};


} // namespace FluidRenderer
