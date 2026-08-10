#include "Renderer.h"

#include <vulkan/vulkan_raii.hpp>
#include <SDL3/SDL.h>
#include <SDL3/SDL_vulkan.h>

namespace {
#ifdef NDEBUG
	constexpr bool enableValidationLayers = false;
#else
	constexpr bool enableValidationLayers = true;
#endif
}

namespace FluidRenderer {

void Renderer::Initialise(SDL_Window* window) {
	this->window_ = window;

	CreateInstance();
}

/* ---------- Initialise ---------- */

// Connection between your application and the Vulkan library
// Additionally, specifies details about the application to the driver
void Renderer::CreateInstance() {

	// Optional info about application
	constexpr vk::ApplicationInfo appInfo{
		.pApplicationName = "FluidSolver",
		.applicationVersion = VK_MAKE_VERSION(1, 0, 0),
		.pEngineName = nullptr,
		.engineVersion = VK_MAKE_VERSION(1, 0, 0),
		.apiVersion = vk::ApiVersion14 };

	// Check for requested validation layers
	std::vector<char const*> requiredLayers;
	if (enableValidationLayers) {
		requiredLayers.assign(validationLayers.begin(), validationLayers.end());
	}

	auto layerProperties = context_.enumerateInstanceLayerProperties();
	auto unsupportedLayerIt = std::ranges::find_if(requiredLayers, [&layerProperties](auto const& requiredLayer) {
		return std::ranges::none_of(layerProperties, [requiredLayer](auto const& layerProperty) { return strcmp(layerProperty.layerName, requiredLayer) == 0; });
		});

	if (unsupportedLayerIt != requiredLayers.end()) {
		throw std::runtime_error(std::string("Required layer not supported: ") + std::string(*unsupportedLayerIt));
	}


	// Require an extension to interface with the window system, use SDL to get
	Uint32 count_instance_extensions;
	const char* const* instance_extensions = SDL_Vulkan_GetInstanceExtensions(&count_instance_extensions);

	if (instance_extensions == nullptr) {
		throw std::runtime_error(std::string("SDL_Vulkan_GetInstanceExtensions Error: ") + SDL_GetError());
	}

	std::vector<const char*> instance_extensions_list;
	instance_extensions_list.reserve(count_instance_extensions + 1);

	for (Uint32 i = 0; i < count_instance_extensions; ++i) {
		instance_extensions_list.push_back(instance_extensions[i]);
	}

	auto extensionProperties = context_.enumerateInstanceExtensionProperties();
	auto unsupportedPropertyIt = std::ranges::find_if(instance_extensions_list, [&extensionProperties](auto const& requiredExtension) {
		return std::ranges::none_of(extensionProperties, [requiredExtension](auto const& extensionProperty) { return strcmp(extensionProperty.extensionName, requiredExtension) == 0; });
		});

	if (unsupportedPropertyIt != instance_extensions_list.end()) {
		throw std::runtime_error("Required extension not supported: " + std::string(*unsupportedPropertyIt));

	}

	
	vk::InstanceCreateInfo createInfo{
		.pApplicationInfo = &appInfo,
		.enabledExtensionCount = static_cast<Uint32>(instance_extensions_list.size()),
		.ppEnabledExtensionNames = instance_extensions_list.data()
	};

	instance_ = vk::raii::Instance(context_, createInfo);
}

} // namespace FluidRenderer
