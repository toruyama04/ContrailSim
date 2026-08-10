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
	SetupDebugMessenger();
	CreateSurface();
	PickPhysicalDevice();
	CreateLogicalDevice();
	CreateSwapChain();
	CreateImageViews();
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

	if (enableValidationLayers) {
		instance_extensions_list.push_back(vk::EXTDebugUtilsExtensionName);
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
		.enabledLayerCount = static_cast<uint32_t>(requiredLayers.size()),
		.ppEnabledLayerNames = requiredLayers.data(),
		.enabledExtensionCount = static_cast<Uint32>(instance_extensions_list.size()),
		.ppEnabledExtensionNames = instance_extensions_list.data()
	};

	instance_ = vk::raii::Instance(context_, createInfo);
}

void Renderer::SetupDebugMessenger() {
	if (!enableValidationLayers) return;
	
	vk::DebugUtilsMessageSeverityFlagsEXT severityFlags(vk::DebugUtilsMessageSeverityFlagBitsEXT::eWarning |
		vk::DebugUtilsMessageSeverityFlagBitsEXT::eError);
	vk::DebugUtilsMessageTypeFlagsEXT     messageTypeFlags(
		vk::DebugUtilsMessageTypeFlagBitsEXT::eGeneral | vk::DebugUtilsMessageTypeFlagBitsEXT::ePerformance | 
		vk::DebugUtilsMessageTypeFlagBitsEXT::eValidation);
	vk::DebugUtilsMessengerCreateInfoEXT debugUtilsMessengerCreateInfoEXT{ 
		.messageSeverity = severityFlags,
		.messageType = messageTypeFlags,
		.pfnUserCallback = &debugCallback };
	debugMessenger_ = instance_.createDebugUtilsMessengerEXT(debugUtilsMessengerCreateInfoEXT);
}

void Renderer::CreateSurface() {
	VkSurfaceKHR _surface;
	if (SDL_Vulkan_CreateSurface(window_, *instance_, nullptr, &_surface) == 0) {
		throw std::runtime_error(std::string("failed to create window surface!") + SDL_GetError());
	}
	surface_ = vk::raii::SurfaceKHR(instance_, _surface);
}

void Renderer::PickPhysicalDevice() {
	std::vector<vk::raii::PhysicalDevice> devices = instance_.enumeratePhysicalDevices();

	if (devices.empty()) throw std::runtime_error("failed to find GPUs with Vulkan support");

	const auto devIter = std::ranges::find_if(devices, [&](auto const& device) {
		/*
		* use device.getProperties() for essential: name, type, supported version
		* use device.getFeatures() for optional: texture compression, 64-bit floats (double), multi viewport rendering
		*/

		bool supportsVulkan1_4 = device.getProperties().apiVersion >= VK_API_VERSION_1_4;

		/*
		* Almost every operation in Vulkan requires commands to be submitted to a queue
		* The queue family determines which commands you can use, here, we want one that supports graphics commands
		*/
		auto queueFamilies = device.getQueueFamilyProperties();
		bool supportsGraphics = std::ranges::any_of(queueFamilies, [](auto const& qfp) { return (qfp.queueFlags & vk::QueueFlagBits::eGraphics) || (qfp.queueFlags & vk::QueueFlagBits::eCompute); });

		auto availableDeviceExt = device.enumerateDeviceExtensionProperties();
		bool supportsAllRequiredExtensions = std::ranges::all_of(requiredDeviceExtension, [&availableDeviceExt](auto const& required) {
			return std::ranges::any_of(availableDeviceExt, [required](auto const& available) { return strcmp(available.extensionName, required) == 0; }); });

		auto features = device.template getFeatures2<vk::PhysicalDeviceFeatures2, vk::PhysicalDeviceVulkan13Features, vk::PhysicalDeviceExtendedDynamicStateFeaturesEXT>();
		bool supportsRequiredFeatures = features.template get<vk::PhysicalDeviceVulkan13Features>().dynamicRendering && features.template get<vk::PhysicalDeviceExtendedDynamicStateFeaturesEXT>().extendedDynamicState;

		return supportsVulkan1_4 && supportsGraphics && supportsAllRequiredExtensions && supportsRequiredFeatures;
		});
	if (devIter == devices.end())
	{
		throw std::runtime_error("failed to find a suitable GPU");
	}

	physicalDevice_ = *devIter;
}

void Renderer::CreateLogicalDevice() {
	std::vector<vk::QueueFamilyProperties> queueFamilyProperties = physicalDevice_.getQueueFamilyProperties();

	// get the first index into queueFamilyProperties which supports both graphics and present
	uint32_t queueIndex = ~0;
	for (uint32_t qfpIndex = 0; qfpIndex < queueFamilyProperties.size(); qfpIndex++)
	{
		if ((queueFamilyProperties[qfpIndex].queueFlags & vk::QueueFlagBits::eGraphics) &&
			physicalDevice_.getSurfaceSupportKHR(qfpIndex, *surface_))
		{
			// found a queue family that supports both graphics and present
			queueIndex = qfpIndex;
			break;
		}
	}
	if (queueIndex == ~0)
	{
		throw std::runtime_error("Could not find a queue for graphics and present -> terminating");
	}

	// query for Vulkan 1.3 features
	vk::StructureChain<vk::PhysicalDeviceFeatures2,
		vk::PhysicalDeviceVulkan11Features,
		vk::PhysicalDeviceVulkan13Features,
		vk::PhysicalDeviceExtendedDynamicStateFeaturesEXT>
		featureChain = {
			{},
			{.shaderDrawParameters = true},
			{.dynamicRendering = true},
			{.extendedDynamicState = true}
	};

	// create a Device
	float queuePriority = 0.5f;
	vk::DeviceQueueCreateInfo deviceQueueCreateInfo{ 
		.queueFamilyIndex = queueIndex,
		.queueCount = 1, 
		.pQueuePriorities = &queuePriority };
	vk::DeviceCreateInfo deviceCreateInfo{ 
		.pNext = &featureChain.get<vk::PhysicalDeviceFeatures2>(),
		.queueCreateInfoCount = 1,
		.pQueueCreateInfos = &deviceQueueCreateInfo,
		.enabledExtensionCount = static_cast<uint32_t>(requiredDeviceExtension.size()),
		.ppEnabledExtensionNames = requiredDeviceExtension.data() };

	device_ = vk::raii::Device(physicalDevice_, deviceCreateInfo);
	queue = vk::raii::Queue(device_, queueIndex, 0);
}

void Renderer::CreateSwapChain() {
	auto surfaceCapabilities = physicalDevice_.getSurfaceCapabilitiesKHR(*surface_);

	// choose swap extent
	if (surfaceCapabilities.currentExtent.width != 0xFFFFFFFF) {
		swapChainExtent_ =  surfaceCapabilities.currentExtent;
	}
	else {
		int width = 0;
		int height = 0;
		SDL_GetWindowSizeInPixels(window_, &width, &height);
		swapChainExtent_ = {
			std::clamp<uint32_t>(static_cast<uint32_t>(width), surfaceCapabilities.minImageExtent.width, surfaceCapabilities.maxImageExtent.width),
			std::clamp<uint32_t>(static_cast<uint32_t>(height), surfaceCapabilities.minImageExtent.height, surfaceCapabilities.maxImageExtent.height)
		};
	}

	// choose swap min image count
	uint32_t minImageCount = std::max(3u, surfaceCapabilities.minImageCount);
	if ((0 < surfaceCapabilities.maxImageCount) && (surfaceCapabilities.maxImageCount < minImageCount))
	{
		minImageCount = surfaceCapabilities.maxImageCount;
	}

	std::vector<vk::SurfaceFormatKHR> const& availableFormats = physicalDevice_.getSurfaceFormatsKHR(*surface_);
	assert(!availableFormats.empty());
	const auto formatIt = std::ranges::find_if(
		availableFormats,
		[](const auto& format) { return format.format == vk::Format::eB8G8R8A8Srgb && format.colorSpace == vk::ColorSpaceKHR::eSrgbNonlinear; });
	swapChainSurfaceFormat_ = formatIt != availableFormats.end() ? *formatIt : availableFormats[0];

	std::vector<vk::PresentModeKHR> availablePresentModes = physicalDevice_.getSurfacePresentModesKHR(*surface_);
	assert(std::ranges::any_of(availablePresentModes, [](auto presentMode) { return presentMode == vk::PresentModeKHR::eFifo; }));
	vk::PresentModeKHR presentMode = std::ranges::any_of(availablePresentModes, [](const vk::PresentModeKHR value) { 
		return vk::PresentModeKHR::eMailbox == value; }) ? vk::PresentModeKHR::eMailbox : vk::PresentModeKHR::eFifo;

	vk::SwapchainCreateInfoKHR swapChainCreateInfo{ .surface = *surface_,
		.minImageCount = minImageCount,
		.imageFormat = swapChainSurfaceFormat_.format,
		.imageColorSpace = swapChainSurfaceFormat_.colorSpace,
		.imageExtent = swapChainExtent_,
		.imageArrayLayers = 1,
		.imageUsage = vk::ImageUsageFlagBits::eColorAttachment,
		.imageSharingMode = vk::SharingMode::eExclusive,
		.preTransform = surfaceCapabilities.currentTransform,
		.compositeAlpha = vk::CompositeAlphaFlagBitsKHR::eOpaque,
		.presentMode = presentMode,
		.clipped = true };

	swapChain_ = vk::raii::SwapchainKHR(device_, swapChainCreateInfo);
	swapChainImages_ = swapChain_.getImages();
}

void Renderer::CreateImageViews() {
	assert(swapChainImageViews_.empty());

	vk::ImageViewCreateInfo imageViewCreateInfo{ 
		.viewType = vk::ImageViewType::e2D,
		.format = swapChainSurfaceFormat_.format,
		.subresourceRange = { vk::ImageAspectFlagBits::eColor, 0, 1, 0, 1 } };

	for (auto& image : swapChainImages_)
	{
		imageViewCreateInfo.image = image;
		swapChainImageViews_.emplace_back(device_, imageViewCreateInfo);
	}
}

VKAPI_ATTR vk::Bool32 VKAPI_CALL Renderer::debugCallback(vk::DebugUtilsMessageSeverityFlagBitsEXT severity, vk::DebugUtilsMessageTypeFlagsEXT type,
	const vk::DebugUtilsMessengerCallbackDataEXT* pCallbackData, void*) {
	if (severity == vk::DebugUtilsMessageSeverityFlagBitsEXT::eError || severity == vk::DebugUtilsMessageSeverityFlagBitsEXT::eWarning) {
		std::cerr << "validation layer: type " << to_string(type) << " msg: " << pCallbackData->pMessage << std::endl;
	}

	return vk::False;
}

} // namespace FluidRenderer
