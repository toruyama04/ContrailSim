#pragma once

#include <vulkan/vulkan_raii.hpp>
#include <SDL3/SDL.h>

namespace FluidRenderer {

class Renderer {

public:
	void Initialise(SDL_Window* window);

private:
	void CreateInstance();

	SDL_Window* window_ = nullptr;

	const std::vector<char const*> validationLayers = {
		"VK_LAYER_KHRONOS_validation"
	};


	vk::raii::Context context_;
	vk::raii::Instance instance_ = nullptr;
};


} // namespace FluidRenderer
