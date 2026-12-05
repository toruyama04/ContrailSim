#include "Renderer.h"

#include "SimulationData.h"

#include <vulkan/vulkan_raii.hpp>
#include <SDL3/SDL.h>
#include <SDL3/SDL_vulkan.h>
#include <imgui.h>
#include <imgui_impl_sdl3.h>
#include <imgui_impl_vulkan.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <glm/ext/matrix_clip_space.hpp>
#include <glm/ext/matrix_transform.hpp>
#include <iterator>
#include <limits>
#include <memory>
#include <stdexcept>
#include <utility>

/* Lots of content was written following https://docs.vulkan.org/spec/latest/index.html */

namespace {
#ifdef NDEBUG
	constexpr bool enableValidationLayers = false;
#else
	constexpr bool enableValidationLayers = true;
#endif

	struct CameraPushConstants {
		glm::mat4 viewProjection;
		glm::vec4 planeAltitude;
		glm::vec4 origin;
	};
	constexpr float altitudeWorldUnitsPerKm = 1.0f; // Rendering scale
	constexpr double maxSpriteScale = 3.0; // Illustrative diameter multiplier.

	struct ParticleVertex {
		float x;
		float y;
		float z;
		float maturePlume;
		float intensity;
		float spriteScale;
	};

	std::vector<uint32_t> readShader(const std::filesystem::path& path) {
		std::ifstream file(path, std::ios::binary | std::ios::ate);
		if (!file) {
			throw std::runtime_error("Could not open shader: " + path.string());
		}
		const auto end = file.tellg();
		if (end < 0 || end % static_cast<std::streamoff>(sizeof(uint32_t)) != 0) {
			throw std::runtime_error("Invalid SPIR-V shader size: " + path.string());
		}
		std::vector<uint32_t> code(static_cast<size_t>(end) / sizeof(uint32_t));
		file.seekg(0);
		file.read(reinterpret_cast<char*>(code.data()), static_cast<std::streamsize>(end));
		if (!file) {
			throw std::runtime_error("Could not read shader: " + path.string());
		}
		return code;
	}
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
	CreateCommandResources();
	CreateEarthTexture();
	CreateGraphicsPipeline();
	CreateParticlePipeline();

	IMGUI_CHECKVERSION();
	ImGui::CreateContext();
	imguiContextCreated_ = true;
	ImGui::GetIO().IniFilename = nullptr;
	if (!ImGui_ImplSDL3_InitForVulkan(window_)) {
		throw std::runtime_error("Failed to initialize ImGui SDL3 backend");
	}
	InitialiseImGuiVulkan();
}

void Renderer::InitialiseImGuiVulkan() {
	const VkFormat colorFormat = static_cast<VkFormat>(swapChainSurfaceFormat_.format);
	ImGui_ImplVulkan_InitInfo info{};
	info.ApiVersion = VK_API_VERSION_1_4;
	info.Instance = static_cast<VkInstance>(*instance_);
	info.PhysicalDevice = static_cast<VkPhysicalDevice>(*physicalDevice_);
	info.Device = static_cast<VkDevice>(*device_);
	info.QueueFamily = queueFamilyIndex_;
	info.Queue = static_cast<VkQueue>(*queue_);
	info.DescriptorPoolSize = IMGUI_IMPL_VULKAN_MINIMUM_SAMPLED_IMAGE_POOL_SIZE;
	info.MinImageCount = 2;
	info.ImageCount = static_cast<uint32_t>(swapChainImages_.size());
	info.UseDynamicRendering = true;
	info.PipelineInfoMain.PipelineRenderingCreateInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO;
	info.PipelineInfoMain.PipelineRenderingCreateInfo.colorAttachmentCount = 1;
	info.PipelineInfoMain.PipelineRenderingCreateInfo.pColorAttachmentFormats = &colorFormat;
	info.CheckVkResultFn = [](VkResult result) {
		if (result < 0) {
			throw std::runtime_error("ImGui Vulkan error: " + std::to_string(result));
		}
	};
	if (!ImGui_ImplVulkan_Init(&info)) {
		throw std::runtime_error("Failed to initialize ImGui Vulkan backend");
	}
}

void Renderer::ZoomCamera(float wheelDelta) noexcept {
	const float requestedZoom = cameraZoom_ * std::pow(0.9f, wheelDelta);
	// Keep a representable eye-target separation and avoid overflow in camera matrix math.
	constexpr float minZoom = 0.001f;
	constexpr float maxZoom = 100000.0f;
	cameraZoom_ = std::clamp(requestedZoom, minZoom, maxZoom);
}

void Renderer::MoveCamera(const std::vector<FluidSolver::Particle>& particles, bool later) {
	particleCamera_.Move(particles, later);
}

void Renderer::FollowNewestParticle() noexcept {
	particleCamera_.FollowNewest();
}

void Renderer::RequestResize() noexcept {
	resizeRequested_ = true;
}

void Renderer::Cleanup() {
	if (deviceInitialized_) {
		device_.waitIdle();
	}

	if (imguiContextCreated_) {
		if (ImGui::GetIO().BackendRendererUserData != nullptr) {
			ImGui_ImplVulkan_Shutdown();
		}
		if (ImGui::GetIO().BackendPlatformUserData != nullptr) {
			ImGui_ImplSDL3_Shutdown();
		}
		ImGui::DestroyContext();
		imguiContextCreated_ = false;
	}

	renderFinished_ = nullptr;
	imageAvailable_ = nullptr;
	if (mappedParticleBuffer_ != nullptr) {
		particleBufferMemory_.unmapMemory();
		mappedParticleBuffer_ = nullptr;
	}
	particleBuffer_ = nullptr;
	particleBufferMemory_ = nullptr;
	commandBuffer_ = nullptr;
	commandPool_ = nullptr;
	frameFence_ = nullptr;
	particlePipeline_ = nullptr;
	graphicsPipeline_ = nullptr;
	pipelineLayout_ = nullptr;
	textureDescriptorSet_ = nullptr;
	textureDescriptorPool_ = nullptr;
	earthTextureSampler_ = nullptr;
	earthTextureView_ = nullptr;
	earthTexture_ = nullptr;
	earthTextureMemory_ = nullptr;
	textureSetLayout_ = nullptr;
	swapChainImageViews_.clear();
	swapChainImages_.clear();
	swapChain_ = nullptr;
	device_ = nullptr;
	deviceInitialized_ = false;
	surface_ = nullptr;
	debugMessenger_ = nullptr;
	instance_ = nullptr;
	window_ = nullptr;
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
	
	vk::DebugUtilsMessageSeverityFlagsEXT severityFlags(vk::DebugUtilsMessageSeverityFlagBitsEXT::eWarning | vk::DebugUtilsMessageSeverityFlagBitsEXT::eError);
	vk::DebugUtilsMessageTypeFlagsEXT messageTypeFlags(vk::DebugUtilsMessageTypeFlagBitsEXT::eGeneral | vk::DebugUtilsMessageTypeFlagBitsEXT::ePerformance | vk::DebugUtilsMessageTypeFlagBitsEXT::eValidation);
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

		const auto properties = device.getProperties();
		bool supportsVulkan1_4 = properties.apiVersion >= VK_API_VERSION_1_4;
		bool supportsPointSize = properties.limits.pointSizeRange[0] <= 10.0f && properties.limits.pointSizeRange[1] >= 10.0f; // using large points property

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
		bool supportsRequiredFeatures = features.template get<vk::PhysicalDeviceFeatures2>().features.largePoints &&
			features.template get<vk::PhysicalDeviceVulkan13Features>().dynamicRendering && features.template get<vk::PhysicalDeviceExtendedDynamicStateFeaturesEXT>().extendedDynamicState;

		return supportsVulkan1_4 && supportsGraphics && supportsAllRequiredExtensions && supportsRequiredFeatures && supportsPointSize;
	});
	if (devIter == devices.end()) throw std::runtime_error("failed to find a suitable GPU with 10-pixel large point support");

	physicalDevice_ = *devIter;
	maxPointSize_ = std::min(64.0f, physicalDevice_.getProperties().limits.pointSizeRange[1]);
}

void Renderer::CreateLogicalDevice() {
	std::vector<vk::QueueFamilyProperties> queueFamilyProperties = physicalDevice_.getQueueFamilyProperties();

	// get the first index into queueFamilyProperties which supports both graphics and present
	uint32_t queueIndex = ~0;
	for (uint32_t qfpIndex = 0; qfpIndex < queueFamilyProperties.size(); qfpIndex++)
	{
		if ((queueFamilyProperties[qfpIndex].queueFlags & vk::QueueFlagBits::eGraphics) && physicalDevice_.getSurfaceSupportKHR(qfpIndex, *surface_)) {
			// found a queue family that supports both graphics and present
			queueIndex = qfpIndex;
			break;
		}
	}
	if (queueIndex == ~0) {
		throw std::runtime_error("Could not find a queue for graphics and present -> terminating");
	}
	queueFamilyIndex_ = queueIndex;

	// query for Vulkan 1.3 features
	vk::StructureChain<vk::PhysicalDeviceFeatures2, vk::PhysicalDeviceVulkan11Features, vk::PhysicalDeviceVulkan13Features, vk::PhysicalDeviceExtendedDynamicStateFeaturesEXT> featureChain = {
		{.features = {.largePoints = true}},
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
	deviceInitialized_ = true;
	queue_ = vk::raii::Queue(device_, queueIndex, 0);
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
	if ((0 < surfaceCapabilities.maxImageCount) && (surfaceCapabilities.maxImageCount < minImageCount)) {
		minImageCount = surfaceCapabilities.maxImageCount;
	}

	std::vector<vk::SurfaceFormatKHR> const& availableFormats = physicalDevice_.getSurfaceFormatsKHR(*surface_);
	assert(!availableFormats.empty());
	const auto formatIt = std::ranges::find_if(availableFormats, [](const auto& format) {
		return format.format == vk::Format::eB8G8R8A8Srgb && format.colorSpace == vk::ColorSpaceKHR::eSrgbNonlinear;
	});

	swapChainSurfaceFormat_ = formatIt != availableFormats.end() ? *formatIt : availableFormats[0];

	std::vector<vk::PresentModeKHR> availablePresentModes = physicalDevice_.getSurfacePresentModesKHR(*surface_);
	assert(std::ranges::any_of(availablePresentModes, [](auto presentMode) { return presentMode == vk::PresentModeKHR::eFifo; }));
	vk::PresentModeKHR presentMode = std::ranges::any_of(availablePresentModes, [](const vk::PresentModeKHR value) { 
		return vk::PresentModeKHR::eMailbox == value; 
	}) ? vk::PresentModeKHR::eMailbox : vk::PresentModeKHR::eFifo;

	vk::SwapchainCreateInfoKHR swapChainCreateInfo{ 
		.surface = *surface_,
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

	swapChainCreateInfo.oldSwapchain = static_cast<VkSwapchainKHR>(*swapChain_) != VK_NULL_HANDLE ? *swapChain_ : vk::SwapchainKHR{};
	vk::raii::SwapchainKHR newSwapChain(device_, swapChainCreateInfo);
	swapChain_ = std::move(newSwapChain);
	swapChainImages_ = swapChain_.getImages();
}

void Renderer::CreateImageViews() {
	assert(swapChainImageViews_.empty());

	vk::ImageViewCreateInfo imageViewCreateInfo{ 
		.viewType = vk::ImageViewType::e2D,
		.format = swapChainSurfaceFormat_.format,
		.subresourceRange = { vk::ImageAspectFlagBits::eColor, 0, 1, 0, 1 } };

	for (auto& image : swapChainImages_) {
		imageViewCreateInfo.image = image;
		swapChainImageViews_.emplace_back(device_, imageViewCreateInfo);
	}
}

void Renderer::CreateEarthTexture() {
	// Keep SDL surfaces scoped to this upload and convert to the pixel layout expected by the Vulkan image.
	using SurfacePtr = std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)>;
	SurfacePtr source(SDL_LoadBMP(FLUID_EARTH_BMP), SDL_DestroySurface);
	SurfacePtr rgba(SDL_ConvertSurface(source.get(), SDL_PIXELFORMAT_RGBA32), SDL_DestroySurface);

	const auto width = static_cast<uint32_t>(rgba->w);
	const auto height = static_cast<uint32_t>(rgba->h);

	const vk::DeviceSize imageSize = static_cast<vk::DeviceSize>(width) * height * 4;
	planeHalfDepth_ = 100.0f * static_cast<float>(height) / static_cast<float>(width);

	// The upload buffer needs host-visible memory; the sampled image uses device-local memory.
	const auto findMemoryType = [this](uint32_t typeFilter, vk::MemoryPropertyFlags properties) {
		const auto memoryProperties = physicalDevice_.getMemoryProperties();
		for (uint32_t i = 0; i < memoryProperties.memoryTypeCount; ++i) {
			if ((typeFilter & (1u << i)) && (memoryProperties.memoryTypes[i].propertyFlags & properties) == properties) {
				return i;
			}
		}
		throw std::runtime_error("No compatible Vulkan memory type for Earth texture");
	};

	vk::raii::Buffer stagingBuffer(device_, vk::BufferCreateInfo{
		.size = imageSize,
		.usage = vk::BufferUsageFlagBits::eTransferSrc,
		.sharingMode = vk::SharingMode::eExclusive
	});
	const auto stagingRequirements = stagingBuffer.getMemoryRequirements();
	vk::raii::DeviceMemory stagingMemory(device_, vk::MemoryAllocateInfo{
		.allocationSize = stagingRequirements.size,
		.memoryTypeIndex = findMemoryType(stagingRequirements.memoryTypeBits, vk::MemoryPropertyFlagBits::eHostVisible | vk::MemoryPropertyFlagBits::eHostCoherent)
	});
	stagingBuffer.bindMemory(*stagingMemory, 0);

	// SDL rows may have padding, so copy each row into tightly packed staging data.
	auto* mappedPixels = static_cast<std::byte*>(stagingMemory.mapMemory(0, imageSize));
	const auto* sourcePixels = static_cast<const std::byte*>(rgba->pixels);
	for (uint32_t row = 0; row < height; ++row) {
		std::memcpy(mappedPixels + static_cast<size_t>(row) * width * 4, sourcePixels + static_cast<size_t>(row) * rgba->pitch, static_cast<size_t>(width) * 4);
	}
	stagingMemory.unmapMemory();

	const vk::ImageCreateInfo imageInfo{
		.imageType = vk::ImageType::e2D,
		.format = vk::Format::eR8G8B8A8Srgb,
		.extent = { width, height, 1 },
		.mipLevels = 1,
		.arrayLayers = 1,
		.samples = vk::SampleCountFlagBits::e1,
		.tiling = vk::ImageTiling::eOptimal,
		.usage = vk::ImageUsageFlagBits::eTransferDst | vk::ImageUsageFlagBits::eSampled,
		.sharingMode = vk::SharingMode::eExclusive,
		.initialLayout = vk::ImageLayout::eUndefined
	};
	earthTexture_ = vk::raii::Image(device_, imageInfo);
	const auto imageRequirements = earthTexture_.getMemoryRequirements();
	earthTextureMemory_ = vk::raii::DeviceMemory(device_, vk::MemoryAllocateInfo{
		.allocationSize = imageRequirements.size,
		.memoryTypeIndex = findMemoryType(imageRequirements.memoryTypeBits, vk::MemoryPropertyFlagBits::eDeviceLocal)
	});
	earthTexture_.bindMemory(*earthTextureMemory_, 0);

	// Transition to copy layout, upload once, then leave the image ready for fragment sampling.
	commandBuffer_.reset();
	commandBuffer_.begin(vk::CommandBufferBeginInfo{
		.flags = vk::CommandBufferUsageFlagBits::eOneTimeSubmit
	});
	const vk::ImageMemoryBarrier toTransfer{
		.dstAccessMask = vk::AccessFlagBits::eTransferWrite,
		.oldLayout = vk::ImageLayout::eUndefined,
		.newLayout = vk::ImageLayout::eTransferDstOptimal,
		.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
		.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
		.image = *earthTexture_,
		.subresourceRange = { vk::ImageAspectFlagBits::eColor, 0, 1, 0, 1 }
	};
	commandBuffer_.pipelineBarrier(vk::PipelineStageFlagBits::eTopOfPipe, vk::PipelineStageFlagBits::eTransfer, {}, {}, {}, toTransfer);
	const vk::BufferImageCopy copyRegion{
		.imageSubresource = { vk::ImageAspectFlagBits::eColor, 0, 0, 1 },
		.imageExtent = { width, height, 1 }
	};
	commandBuffer_.copyBufferToImage(*stagingBuffer, *earthTexture_, vk::ImageLayout::eTransferDstOptimal, copyRegion);
	const vk::ImageMemoryBarrier toShaderRead{
		.srcAccessMask = vk::AccessFlagBits::eTransferWrite,
		.dstAccessMask = vk::AccessFlagBits::eShaderRead,
		.oldLayout = vk::ImageLayout::eTransferDstOptimal,
		.newLayout = vk::ImageLayout::eShaderReadOnlyOptimal,
		.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
		.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
		.image = *earthTexture_,
		.subresourceRange = { vk::ImageAspectFlagBits::eColor, 0, 1, 0, 1 }
	};
	commandBuffer_.pipelineBarrier(vk::PipelineStageFlagBits::eTransfer, vk::PipelineStageFlagBits::eFragmentShader, {}, {}, {}, toShaderRead);
	commandBuffer_.end();
	const vk::CommandBuffer uploadCommandBuffer = *commandBuffer_;
	queue_.submit(vk::SubmitInfo{
		.commandBufferCount = 1,
		.pCommandBuffers = &uploadCommandBuffer
	}, nullptr);
	queue_.waitIdle();
	// The upload is complete, so the temporary staging resources are no longer needed.
	stagingBuffer = nullptr;
	stagingMemory = nullptr;

	// The view and sampler are the shader-facing handles for the uploaded image.
	earthTextureView_ = vk::raii::ImageView(device_, vk::ImageViewCreateInfo{
		.image = *earthTexture_,
		.viewType = vk::ImageViewType::e2D,
		.format = vk::Format::eR8G8B8A8Srgb,
		.subresourceRange = { vk::ImageAspectFlagBits::eColor, 0, 1, 0, 1 }
	});
	earthTextureSampler_ = vk::raii::Sampler(device_, vk::SamplerCreateInfo{
		.magFilter = vk::Filter::eLinear,
		.minFilter = vk::Filter::eLinear,
		.mipmapMode = vk::SamplerMipmapMode::eNearest,
		.addressModeU = vk::SamplerAddressMode::eRepeat,
		.addressModeV = vk::SamplerAddressMode::eClampToEdge,
		.addressModeW = vk::SamplerAddressMode::eClampToEdge,
		.maxLod = 0.0f
	});

	// Bind one combined image/sampler descriptor at set 0, binding 0 in plane.frag.
	const vk::DescriptorSetLayoutBinding textureBinding{
		.binding = 0,
		.descriptorType = vk::DescriptorType::eCombinedImageSampler,
		.descriptorCount = 1,
		.stageFlags = vk::ShaderStageFlagBits::eFragment
	};
	textureSetLayout_ = vk::raii::DescriptorSetLayout(device_, vk::DescriptorSetLayoutCreateInfo{
		.bindingCount = 1,
		.pBindings = &textureBinding
	});
	const vk::DescriptorPoolSize poolSize{
		.type = vk::DescriptorType::eCombinedImageSampler,
		.descriptorCount = 1
	};
	textureDescriptorPool_ = vk::raii::DescriptorPool(device_, vk::DescriptorPoolCreateInfo{
		.flags = vk::DescriptorPoolCreateFlagBits::eFreeDescriptorSet,
		.maxSets = 1,
		.poolSizeCount = 1,
		.pPoolSizes = &poolSize
	});
	const vk::DescriptorSetLayout descriptorLayout = *textureSetLayout_;
	auto descriptorSets = device_.allocateDescriptorSets(vk::DescriptorSetAllocateInfo{
		.descriptorPool = *textureDescriptorPool_,
		.descriptorSetCount = 1,
		.pSetLayouts = &descriptorLayout
	});
	textureDescriptorSet_ = std::move(descriptorSets.front());
	const vk::DescriptorImageInfo imageDescriptor{
		.sampler = *earthTextureSampler_,
		.imageView = *earthTextureView_,
		.imageLayout = vk::ImageLayout::eShaderReadOnlyOptimal
	};
	const vk::WriteDescriptorSet textureWrite{
		.dstSet = *textureDescriptorSet_,
		.dstBinding = 0,
		.descriptorCount = 1,
		.descriptorType = vk::DescriptorType::eCombinedImageSampler,
		.pImageInfo = &imageDescriptor
	};
	device_.updateDescriptorSets(textureWrite, {});
}

/* ----------Graphics Pipeline ----------- */

void Renderer::CreateGraphicsPipeline() {
	// Load the build-generated SPIR-V modules
	const std::filesystem::path shaderDirectory(FLUID_SHADER_DIR); // from CMAKE
	const auto vertexCode = readShader(shaderDirectory / "plane.vert.spv");
	const auto fragmentCode = readShader(shaderDirectory / "plane.frag.spv");

	vk::raii::ShaderModule vertexShader(device_, vk::ShaderModuleCreateInfo{
		.codeSize = vertexCode.size() * sizeof(uint32_t),
		.pCode = vertexCode.data()
	});
	vk::raii::ShaderModule fragmentShader(device_, vk::ShaderModuleCreateInfo{
		.codeSize = fragmentCode.size() * sizeof(uint32_t),
		.pCode = fragmentCode.data()
	});

	const std::array shaderStages{
		vk::PipelineShaderStageCreateInfo{
			.stage = vk::ShaderStageFlagBits::eVertex,
			.module = *vertexShader,
			.pName = "main"
		},
		vk::PipelineShaderStageCreateInfo{
			.stage = vk::ShaderStageFlagBits::eFragment,
			.module = *fragmentShader,
			.pName = "main"
		}
	};
	const vk::PipelineVertexInputStateCreateInfo vertexInputInfo{};
	const vk::PipelineInputAssemblyStateCreateInfo inputAssembly{
		.topology = vk::PrimitiveTopology::eTriangleList
	};
	const vk::PipelineViewportStateCreateInfo viewportState{
		.viewportCount = 1,
		.scissorCount = 1
	};
	const vk::PipelineRasterizationStateCreateInfo rasterizationState{
		.polygonMode = vk::PolygonMode::eFill,
		.cullMode = vk::CullModeFlagBits::eNone,
		.frontFace = vk::FrontFace::eCounterClockwise,
		.lineWidth = 1.0f
	};
	const vk::PipelineMultisampleStateCreateInfo multisampleState{
		.rasterizationSamples = vk::SampleCountFlagBits::e1
	};
	const vk::PipelineColorBlendAttachmentState colorBlendAttachment{
		.blendEnable = VK_FALSE,
		.colorWriteMask = vk::ColorComponentFlagBits::eR | vk::ColorComponentFlagBits::eG | vk::ColorComponentFlagBits::eB | vk::ColorComponentFlagBits::eA
	};
	const vk::PipelineColorBlendStateCreateInfo colorBlendState{
		.logicOp = vk::LogicOp::eCopy,
		.attachmentCount = 1,
		.pAttachments = &colorBlendAttachment
	};
	const std::array dynamicStates{
		vk::DynamicState::eViewport,
		vk::DynamicState::eScissor
	};
	const vk::PipelineDynamicStateCreateInfo dynamicState{
		.dynamicStateCount = static_cast<uint32_t>(dynamicStates.size()),
		.pDynamicStates = dynamicStates.data()
	};
	const vk::PushConstantRange cameraRange{
		.stageFlags = vk::ShaderStageFlagBits::eVertex,
		.offset = 0,
		.size = sizeof(CameraPushConstants)
	};
	// Pass the fixed camera's view-projection transform to the vertex shader.
	const vk::DescriptorSetLayout descriptorLayout = *textureSetLayout_;
	pipelineLayout_ = vk::raii::PipelineLayout(device_, vk::PipelineLayoutCreateInfo{
		.setLayoutCount = 1,
		.pSetLayouts = &descriptorLayout,
		.pushConstantRangeCount = 1,
		.pPushConstantRanges = &cameraRange
	});

	vk::PipelineRenderingCreateInfo renderingInfo{
		.colorAttachmentCount = 1,
		.pColorAttachmentFormats = &swapChainSurfaceFormat_.format
	};
	// Dynamic rendering supplies the swapchain format directly instead of using
	//	a render pass object.
	const vk::GraphicsPipelineCreateInfo pipelineInfo{
		.pNext = &renderingInfo,
		.stageCount = static_cast<uint32_t>(shaderStages.size()),
		.pStages = shaderStages.data(),
		.pVertexInputState = &vertexInputInfo,
		.pInputAssemblyState = &inputAssembly,
		.pViewportState = &viewportState,
		.pRasterizationState = &rasterizationState,
		.pMultisampleState = &multisampleState,
		.pColorBlendState = &colorBlendState,
		.pDynamicState = &dynamicState,
		.layout = *pipelineLayout_,
		.basePipelineIndex = -1
	};
	graphicsPipeline_ = vk::raii::Pipeline(device_, nullptr, pipelineInfo);
}

void Renderer::CreateParticlePipeline() {
	const std::filesystem::path shaderDirectory(FLUID_SHADER_DIR);
	const auto vertexCode = readShader(shaderDirectory / "particle.vert.spv");
	const auto fragmentCode = readShader(shaderDirectory / "particle.frag.spv");

	vk::raii::ShaderModule vertexShader(device_, vk::ShaderModuleCreateInfo{
		.codeSize = vertexCode.size() * sizeof(uint32_t),
		.pCode = vertexCode.data()
	});
	vk::raii::ShaderModule fragmentShader(device_, vk::ShaderModuleCreateInfo{
		.codeSize = fragmentCode.size() * sizeof(uint32_t),
		.pCode = fragmentCode.data()
	});

	const std::array shaderStages{
		vk::PipelineShaderStageCreateInfo{
			.stage = vk::ShaderStageFlagBits::eVertex,
			.module = *vertexShader,
			.pName = "main"
		},
		vk::PipelineShaderStageCreateInfo{
			.stage = vk::ShaderStageFlagBits::eFragment,
			.module = *fragmentShader,
			.pName = "main"
		}
	};

	const vk::VertexInputBindingDescription vertexBinding{
		.binding = 0,
		.stride = sizeof(ParticleVertex),
		.inputRate = vk::VertexInputRate::eVertex
	};
	const std::array vertexAttributes{ // uniform values
		vk::VertexInputAttributeDescription{
			.location = 0,
			.binding = 0,
			.format = vk::Format::eR32G32B32Sfloat,
			.offset = 0
		},
		vk::VertexInputAttributeDescription{
			.location = 1,
			.binding = 0,
			.format = vk::Format::eR32Sfloat,
			.offset = offsetof(ParticleVertex, maturePlume)
		},
		vk::VertexInputAttributeDescription{
			.location = 2,
			.binding = 0,
			.format = vk::Format::eR32Sfloat,
			.offset = offsetof(ParticleVertex, intensity)
		},
		vk::VertexInputAttributeDescription{
			.location = 3,
			.binding = 0,
			.format = vk::Format::eR32Sfloat,
			.offset = offsetof(ParticleVertex, spriteScale)
		}
	};
	const vk::PipelineVertexInputStateCreateInfo vertexInputInfo{
		.vertexBindingDescriptionCount = 1,
		.pVertexBindingDescriptions = &vertexBinding,
		.vertexAttributeDescriptionCount = static_cast<uint32_t>(vertexAttributes.size()),
		.pVertexAttributeDescriptions = vertexAttributes.data()
	};
	const vk::PipelineInputAssemblyStateCreateInfo inputAssembly{
		.topology = vk::PrimitiveTopology::ePointList
	};
	const vk::PipelineViewportStateCreateInfo viewportState{
		.viewportCount = 1,
		.scissorCount = 1
	};
	const vk::PipelineRasterizationStateCreateInfo rasterizationState{
		.polygonMode = vk::PolygonMode::eFill,
		.cullMode = vk::CullModeFlagBits::eNone,
		.frontFace = vk::FrontFace::eCounterClockwise,
		.lineWidth = 1.0f
	};
	const vk::PipelineMultisampleStateCreateInfo multisampleState{
		.rasterizationSamples = vk::SampleCountFlagBits::e1
	};
	const vk::PipelineColorBlendAttachmentState colorBlendAttachment{
		.blendEnable = VK_TRUE,
		.srcColorBlendFactor = vk::BlendFactor::eSrcAlpha,
		.dstColorBlendFactor = vk::BlendFactor::eOneMinusSrcAlpha,
		.colorBlendOp = vk::BlendOp::eAdd,
		.srcAlphaBlendFactor = vk::BlendFactor::eOne,
		.dstAlphaBlendFactor = vk::BlendFactor::eOneMinusSrcAlpha,
		.alphaBlendOp = vk::BlendOp::eAdd,
		.colorWriteMask = vk::ColorComponentFlagBits::eR | vk::ColorComponentFlagBits::eG | vk::ColorComponentFlagBits::eB | vk::ColorComponentFlagBits::eA
	};
	const vk::PipelineColorBlendStateCreateInfo colorBlendState{
		.logicOp = vk::LogicOp::eCopy,
		.attachmentCount = 1,
		.pAttachments = &colorBlendAttachment
	};
	const std::array dynamicStates{
		vk::DynamicState::eViewport,
		vk::DynamicState::eScissor
	};
	const vk::PipelineDynamicStateCreateInfo dynamicState{
		.dynamicStateCount = static_cast<uint32_t>(dynamicStates.size()),
		.pDynamicStates = dynamicStates.data()
	};
	vk::PipelineRenderingCreateInfo renderingInfo{
		.colorAttachmentCount = 1,
		.pColorAttachmentFormats = &swapChainSurfaceFormat_.format
	};
	const vk::GraphicsPipelineCreateInfo pipelineInfo{
		.pNext = &renderingInfo,
		.stageCount = static_cast<uint32_t>(shaderStages.size()),
		.pStages = shaderStages.data(),
		.pVertexInputState = &vertexInputInfo,
		.pInputAssemblyState = &inputAssembly,
		.pViewportState = &viewportState,
		.pRasterizationState = &rasterizationState,
		.pMultisampleState = &multisampleState,
		.pColorBlendState = &colorBlendState,
		.pDynamicState = &dynamicState,
		.layout = *pipelineLayout_,
		.basePipelineIndex = -1
	};
	particlePipeline_ = vk::raii::Pipeline(device_, nullptr, pipelineInfo);
}

void Renderer::CreateCommandResources() {
	// One resettable command buffer is reused because this renderer currently waits for the queue to become idle at the end of each frame.
	commandPool_ = vk::raii::CommandPool(device_, vk::CommandPoolCreateInfo{
		.flags = vk::CommandPoolCreateFlagBits::eResetCommandBuffer,
		.queueFamilyIndex = queueFamilyIndex_
	});
	auto commandBuffers = device_.allocateCommandBuffers(vk::CommandBufferAllocateInfo{
		.commandPool = *commandPool_,
		.level = vk::CommandBufferLevel::ePrimary,
		.commandBufferCount = 1
	});
	commandBuffer_ = std::move(commandBuffers.front());

	// Signal image acquisition and rendering completion for the submit/present sequence in RenderFrame.
	imageAvailable_ = vk::raii::Semaphore(device_, vk::SemaphoreCreateInfo{});
	renderFinished_ = vk::raii::Semaphore(device_, vk::SemaphoreCreateInfo{});
	frameFence_ = vk::raii::Fence(device_, vk::FenceCreateInfo{
		.flags = vk::FenceCreateFlagBits::eSignaled
	});
}

std::size_t Renderer::UpdateParticleBuffer(const std::vector<FluidSolver::Particle>& particleSnapshot, double originX, double originY, double originZ) {
	if (mappedParticleBuffer_ != nullptr) {
		particleBufferMemory_.unmapMemory();
	}
	particleBuffer_ = nullptr;
	particleBufferMemory_ = nullptr;
	particleBufferCapacity_ = particleSnapshot.size();

	const vk::DeviceSize bufferSize = particleBufferCapacity_ * sizeof(ParticleVertex);
	particleBuffer_ = vk::raii::Buffer(device_, vk::BufferCreateInfo{
		.size = bufferSize,
		.usage = vk::BufferUsageFlagBits::eVertexBuffer,
		.sharingMode = vk::SharingMode::eExclusive
	});
	const auto requirements = particleBuffer_.getMemoryRequirements();
	const auto memoryProperties = physicalDevice_.getMemoryProperties();
	uint32_t memoryTypeIndex = 0;
	for (; memoryTypeIndex < memoryProperties.memoryTypeCount; ++memoryTypeIndex) {
		if ((requirements.memoryTypeBits & (1u << memoryTypeIndex)) && (memoryProperties.memoryTypes[memoryTypeIndex].propertyFlags &
			(vk::MemoryPropertyFlagBits::eHostVisible | vk::MemoryPropertyFlagBits::eHostCoherent)) ==
			(vk::MemoryPropertyFlagBits::eHostVisible | vk::MemoryPropertyFlagBits::eHostCoherent)) {
			break;
		}
	}
	if (memoryTypeIndex == memoryProperties.memoryTypeCount) {
		throw std::runtime_error("No host-visible coherent memory type for particle buffer");
	}
	particleBufferMemory_ = vk::raii::DeviceMemory(device_, vk::MemoryAllocateInfo{
		.allocationSize = requirements.size,
		.memoryTypeIndex = memoryTypeIndex
	});
	particleBuffer_.bindMemory(*particleBufferMemory_, 0);
	mappedParticleBuffer_ = particleBufferMemory_.mapMemory(0, bufferSize);

	auto* vertices = static_cast<ParticleVertex*>(mappedParticleBuffer_); // CPU - GPU sync..
	std::size_t visibleCount = 0;
	for (const auto& particle : particleSnapshot) {
		if (particle.state == FluidSolver::ParticleState::Unactivated || particle.state == FluidSolver::ParticleState::Extinguished) {
			continue;
		}
		vertices[visibleCount++] = {
			static_cast<float>(particle.lon * (150.0 / 180.0) - originX),
			static_cast<float>(particle.alt * altitudeWorldUnitsPerKm - originY),
			static_cast<float>(-particle.lat * (static_cast<double>(planeHalfDepth_) * 1.5 / 90.0) - originZ),
			particle.state == FluidSolver::ParticleState::MaturePlume ? 1.0f : 0.0f, // if mature, we change colour
			static_cast<float>(particle.visualIntensity),
			static_cast<float>(std::clamp(std::sqrt(particle.parcelVolume / FluidSolver::simParam.parcel_v), 1.0, maxSpriteScale))
		};
	}
	return visibleCount;
}

void Renderer::RenderFrame(const std::vector<FluidSolver::Particle>& particleSnapshot, double simulationTime) {
	// This single in-flight frame fence also makes the mapped vertex buffer safe to update.
	(void)device_.waitForFences(*frameFence_, true, std::numeric_limits<uint64_t>::max());

	// A minimized window has no drawable extent; retry swapchain creation once SDL reports usable pixel dimensions again.
	if (resizeRequested_ || swapChainExtent_.width == 0 || swapChainExtent_.height == 0) {
		int width = 0;
		int height = 0;

		// adjust window size accordingly, recreate the swapchain
		SDL_GetWindowSizeInPixels(window_, &width, &height);

		// minimised so nothing to render
		if (width <= 0 || height <= 0) {
			return;
		}
		RecreateSwapChain();

		if (resizeRequested_ || swapChainExtent_.width == 0 || swapChainExtent_.height == 0) {
			return;
		}
	}

	uint32_t imageIndex = 0;
	bool recreateAfterPresent = false;
	try {
		// Acquisition can invalidate the swapchain after a resize or surface change.
		const auto [result, acquiredImageIndex] = swapChain_.acquireNextImage(std::numeric_limits<uint64_t>::max(), *imageAvailable_, nullptr);
		imageIndex = acquiredImageIndex;
		recreateAfterPresent = result == vk::Result::eSuboptimalKHR;
	}
	catch (const vk::OutOfDateKHRError&) {
		RecreateSwapChain();
		return;
	}

	ImGui_ImplVulkan_NewFrame();
	ImGui_ImplSDL3_NewFrame();
	ImGui::NewFrame();
	const auto activeParticles = std::count_if(particleSnapshot.begin(), particleSnapshot.end(), [](const auto& particle) {
		return particle.state != FluidSolver::ParticleState::Unactivated && particle.state != FluidSolver::ParticleState::Extinguished;
	});
	const auto& params = FluidSolver::simParam;
	ImGui::Begin("Simulation", nullptr, ImGuiWindowFlags_AlwaysAutoResize);
	ImGui::Text("Time: %.1f s", simulationTime);
	ImGui::Text("Active particles: %zu", static_cast<std::size_t>(activeParticles));
	ImGui::Separator();
	ImGui::Text("Origin (LHR): %.4f, %.4f deg", params.originLat, params.originLon);
	ImGui::Text("Destination (BOS): %.4f, %.4f deg", params.destinationLat, params.destinationLon);
	ImGui::Text("Cruise duration: %.1f s", params.cruiseTime);
	ImGui::Text("Cruise altitude: %.1f km", params.cruiseAlt);
	ImGui::Text("Cruise speed: %.2f m/s", params.cruiseV);
	ImGui::Text("Temperature: %.2f K", params.cruise_temp);
	ImGui::Text("Pressure: %.0f Pa", params.cruise_press);
	ImGui::Text("RH (ice): %.1f%%", params.rh_i);
	ImGui::Separator();
	ImGui::Text("T_SAC: %.1f% K", params.t_SAC);
	ImGui::Text("n_ice before: %.1f", params.soot_per_p);
	ImGui::Text("n_ice after: %.1f", params.n_ice);
	ImGui::Text("f_a: %f%%", params.f_a * 100.0);
	ImGui::Text("f_ns: %f%%", params.f_ns * 100.0);
	ImGui::Separator();
	ImGui::Text("[F] to speed up simulation");
	ImGui::Text("[Space] to pause");
	ImGui::Text("[ArrowKeys] while in pause, move between particles");
	ImGui::End();
	ImGui::Render();

	commandBuffer_.reset();
	commandBuffer_.begin(vk::CommandBufferBeginInfo{
		.flags = vk::CommandBufferUsageFlagBits::eOneTimeSubmit
	});

	// Discard the previous frame's contents because the render pass clears the entire image before drawing.
	const vk::ImageMemoryBarrier toColorAttachment{
		.srcAccessMask = {},
		.dstAccessMask = vk::AccessFlagBits::eColorAttachmentWrite,
		.oldLayout = vk::ImageLayout::eUndefined,
		.newLayout = vk::ImageLayout::eColorAttachmentOptimal,
		.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
		.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
		.image = swapChainImages_[imageIndex],
		.subresourceRange = { vk::ImageAspectFlagBits::eColor, 0, 1, 0, 1 }
	};
	commandBuffer_.pipelineBarrier(vk::PipelineStageFlagBits::eTopOfPipe, vk::PipelineStageFlagBits::eColorAttachmentOutput, {}, {}, {}, toColorAttachment);

	const vk::ClearColorValue clearColor{ // default colour of screen
		.float32 = std::array<float, 4>{ 0.035f, 0.045f, 0.065f, 1.0f }
	};
	const vk::RenderingAttachmentInfo colorAttachment{
		.imageView = *swapChainImageViews_[imageIndex],
		.imageLayout = vk::ImageLayout::eColorAttachmentOptimal,
		.loadOp = vk::AttachmentLoadOp::eClear,
		.storeOp = vk::AttachmentStoreOp::eStore,
		.clearValue = clearColor
	};
	const vk::RenderingInfo renderingInfo{
		.renderArea = { { 0, 0 }, swapChainExtent_ },
		.layerCount = 1,
		.colorAttachmentCount = 1,
		.pColorAttachments = &colorAttachment
	};


	const vk::Viewport viewport{
		.x = 0.0f,
		.y = 0.0f,
		.width = static_cast<float>(swapChainExtent_.width),
		.height = static_cast<float>(swapChainExtent_.height),
		.minDepth = 0.0f,
		.maxDepth = 1.0f
	};
	const vk::Rect2D scissor{ { 0, 0 }, swapChainExtent_ };

	const float aspectRatio = static_cast<float>(swapChainExtent_.width) / static_cast<float>(swapChainExtent_.height);
	const float nearPlane = std::min(0.01f, 0.1f * cameraZoom_);
	auto projection = glm::perspectiveRH_ZO(glm::radians(45.0f), aspectRatio, nearPlane, 1000.0f);
	projection[1][1] *= -1.0f;

	const auto toPlaneX = [](double longitude) {
		return longitude * (150.0 / 180.0);
	};
	const auto toPlaneZ = [this](double latitude) {
		return -latitude * (static_cast<double>(planeHalfDepth_) * 1.5 / 90.0);
	};

	glm::vec3 up(0.0f, 1.0f, 0.0f);
	const float closeFocus = std::clamp((0.1f - cameraZoom_) / 0.09f, 0.0f, 1.0f);

	const float mediumOpacityBoost = 2.0f * std::clamp((1.0f - cameraZoom_) / 0.9f, 0.0f, 1.0f) * (1.0f - closeFocus);
	const FluidSolver::FluidSimulationData::latlon start{ params.originLat, params.originLon };
	const FluidSolver::FluidSimulationData::latlon end{ params.destinationLat, params.destinationLon };

	FluidSolver::FluidSimulationData route;
	const auto selectedTarget = particleCamera_.Target(particleSnapshot);
	const double targetTime = selectedTarget ? selectedTarget->releaseT : simulationTime;
	const double fraction = std::clamp(targetTime / params.cruiseTime, 0.0, 1.0);

	const auto center = route.calcRouteCenter(start, end, fraction);
	const auto before = route.calcRouteCenter(start, end, fraction - 0.0001);
	const auto after = route.calcRouteCenter(start, end, fraction + 0.0001);

	glm::dvec3 target(toPlaneX(center.lon), params.cruiseAlt * altitudeWorldUnitsPerKm, toPlaneZ(center.lat));
	if (selectedTarget) {
		target = glm::dvec3(toPlaneX(selectedTarget->lon), selectedTarget->alt * altitudeWorldUnitsPerKm, toPlaneZ(selectedTarget->lat));
	}

	const glm::vec3 tangent(static_cast<float>(toPlaneX(after.lon) - toPlaneX(before.lon)), 0.0f, static_cast<float>(toPlaneZ(after.lat) - toPlaneZ(before.lat)));
	const glm::vec3 direction = glm::length(tangent) > 0.0f ? glm::normalize(tangent) : glm::vec3(0.0f, 0.0f, -1.0f);
	const glm::vec3 left = glm::cross(direction, up);

	// A manually selected (paused) particle is viewed from the side
	const glm::vec3 eye = (particleCamera_.IsFollowingNewest() ? -0.6f * direction - 0.03f * left + glm::vec3(0.0f, 0.03f, 0.0f) : -0.6f * left + glm::vec3(0.0f, 0.1f, 0.0f)) * cameraZoom_;

	const std::size_t visibleParticleCount = UpdateParticleBuffer(particleSnapshot, target.x, target.y, target.z);
	const auto view = glm::lookAt(eye, glm::vec3(0.0f), up);
	const auto viewProjection = projection * view;
	const float pointSize = std::clamp(10.0f / std::sqrt(cameraZoom_), 10.0f, maxPointSize_);
	const CameraPushConstants camera{viewProjection, glm::vec4(planeHalfDepth_, altitudeWorldUnitsPerKm, 1.0f + 5.0f * closeFocus + mediumOpacityBoost, pointSize), glm::vec4(glm::vec3(target), maxPointSize_)};
	
	// Drawing
	commandBuffer_.beginRendering(renderingInfo);
	commandBuffer_.setViewport(0, viewport);
	commandBuffer_.setScissor(0, scissor);

	// Firstly Draw the floor with the image
	commandBuffer_.bindPipeline(vk::PipelineBindPoint::eGraphics, *graphicsPipeline_);
	const std::array descriptorSets{ *textureDescriptorSet_ };
	commandBuffer_.bindDescriptorSets(vk::PipelineBindPoint::eGraphics, *pipelineLayout_, 0, descriptorSets, {});
	commandBuffer_.pushConstants(*pipelineLayout_, vk::ShaderStageFlagBits::eVertex, 0, sizeof(camera), &camera);
	commandBuffer_.draw(6, 1, 0, 0);

	// Then Draw the Particles
	if (visibleParticleCount != 0) {
		const std::array vertexBuffers{ *particleBuffer_ };
		const std::array<vk::DeviceSize, 1> offsets{ 0 };
		commandBuffer_.bindPipeline(vk::PipelineBindPoint::eGraphics, *particlePipeline_);
		commandBuffer_.bindVertexBuffers(0, vertexBuffers, offsets);
		commandBuffer_.draw(static_cast<uint32_t>(visibleParticleCount), 1, 0, 0);
	}

	// Finally Draw the GUI
	ImGui_ImplVulkan_RenderDrawData(ImGui::GetDrawData(), static_cast<VkCommandBuffer>(*commandBuffer_));
	commandBuffer_.endRendering();

	const vk::ImageMemoryBarrier toPresent{
		.srcAccessMask = vk::AccessFlagBits::eColorAttachmentWrite,
		.dstAccessMask = {},
		.oldLayout = vk::ImageLayout::eColorAttachmentOptimal,
		.newLayout = vk::ImageLayout::ePresentSrcKHR,
		.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
		.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
		.image = swapChainImages_[imageIndex],
		.subresourceRange = { vk::ImageAspectFlagBits::eColor, 0, 1, 0, 1 }
	};

	commandBuffer_.pipelineBarrier(vk::PipelineStageFlagBits::eColorAttachmentOutput, vk::PipelineStageFlagBits::eBottomOfPipe, {}, {}, {}, toPresent);
	commandBuffer_.end();

	const vk::Semaphore imageAvailable = *imageAvailable_;
	const vk::Semaphore renderFinished = *renderFinished_;
	const vk::PipelineStageFlags waitStage = vk::PipelineStageFlagBits::eColorAttachmentOutput;
	const vk::CommandBuffer commandBuffer = *commandBuffer_;
	const vk::SubmitInfo submitInfo{
		.waitSemaphoreCount = 1,
		.pWaitSemaphores = &imageAvailable,
		.pWaitDstStageMask = &waitStage,
		.commandBufferCount = 1,
		.pCommandBuffers = &commandBuffer,
		.signalSemaphoreCount = 1,
		.pSignalSemaphores = &renderFinished
	};
	(void)device_.resetFences(*frameFence_);
	queue_.submit(submitInfo, *frameFence_);

	// Presentation waits until the submitted rendering has signaled completion.
	const vk::SwapchainKHR swapChain = *swapChain_;
	const vk::PresentInfoKHR presentInfo{
		.waitSemaphoreCount = 1,
		.pWaitSemaphores = &renderFinished,
		.swapchainCount = 1,
		.pSwapchains = &swapChain,
		.pImageIndices = &imageIndex
	};
	try {
		const auto result = queue_.presentKHR(presentInfo);
		recreateAfterPresent = recreateAfterPresent || result == vk::Result::eSuboptimalKHR;
	}
	catch (const vk::OutOfDateKHRError&) {
		recreateAfterPresent = true;
	}

	// This simple single-buffer path can now safely reuse its command buffer and  binary semaphores on the next frame.
	queue_.waitIdle();
	if (recreateAfterPresent) {
		RecreateSwapChain();
	}
}

void Renderer::RecreateSwapChain() {
	int width = 0;
	int height = 0;
	SDL_GetWindowSizeInPixels(window_, &width, &height);
	const auto surfaceExtent = physicalDevice_.getSurfaceCapabilitiesKHR(*surface_).currentExtent;
	if ((SDL_GetWindowFlags(window_) & SDL_WINDOW_MINIMIZED) ||
		width <= 0 || height <= 0 || surfaceExtent.width == 0 || surfaceExtent.height == 0) {
		swapChainExtent_ = {};
		return;
	}

	device_.waitIdle();
	ImGui_ImplVulkan_Shutdown();
	swapChainImageViews_.clear();
	swapChainImages_.clear();
	CreateSwapChain();
	CreateImageViews();
	CreateGraphicsPipeline();
	CreateParticlePipeline();
	InitialiseImGuiVulkan();
	resizeRequested_ = false;
}

VKAPI_ATTR vk::Bool32 VKAPI_CALL Renderer::debugCallback(vk::DebugUtilsMessageSeverityFlagBitsEXT severity, vk::DebugUtilsMessageTypeFlagsEXT type,
	const vk::DebugUtilsMessengerCallbackDataEXT* pCallbackData, void*) {
	if (severity == vk::DebugUtilsMessageSeverityFlagBitsEXT::eError || severity == vk::DebugUtilsMessageSeverityFlagBitsEXT::eWarning) {
		std::cerr << "validation layer: type " << to_string(type) << " msg: " << pCallbackData->pMessage << std::endl;
	}

	return vk::False;
}

} // namespace FluidRenderer
