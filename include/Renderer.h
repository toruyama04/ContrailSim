#pragma once

#include <iostream>

#include <vulkan/vulkan_raii.hpp>
#include <SDL3/SDL.h>

namespace FluidRenderer {

class Renderer {

public:
	void Initialise(SDL_Window* window);

private:
	void CreateInstance();
	void SetupDebugMessenger();
	void CreateSurface();
	void PickPhysicalDevice();
	void CreateLogicalDevice();
	void CreateSwapChain();
	void CreateImageViews();

	static VKAPI_ATTR vk::Bool32 VKAPI_CALL debugCallback(vk::DebugUtilsMessageSeverityFlagBitsEXT severity, vk::DebugUtilsMessageTypeFlagsEXT type,
		const vk::DebugUtilsMessengerCallbackDataEXT* pCallbackData, void*);

	SDL_Window* window_ = nullptr;

	const std::vector<char const*> validationLayers = {
		"VK_LAYER_KHRONOS_validation"
	};

	std::vector<const char*> requiredDeviceExtension = {
		vk::KHRSwapchainExtensionName };

	vk::raii::Context context_;
	vk::raii::Instance instance_ = nullptr;
	vk::raii::DebugUtilsMessengerEXT debugMessenger_ = nullptr;
	vk::raii::SurfaceKHR surface_ = nullptr;
	vk::raii::PhysicalDevice physicalDevice_ = nullptr;
	vk::raii::Device device_ = nullptr;
	vk::raii::Queue queue_ = nullptr;
	vk::raii::SwapchainKHR swapChain_ = nullptr;
	std::vector<vk::Image> swapChainImages_;
	vk::SurfaceFormatKHR swapChainSurfaceFormat_;
	vk::Extent2D swapChainExtent_;
	std::vector<vk::raii::ImageView> swapChainImageViews_;
};


} // namespace FluidRenderer
