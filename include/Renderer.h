#pragma once

#include <iostream>
#include <vector>

#include "SimulationData.h"
#include "ParticleCamera.h"

#include <vulkan/vulkan_raii.hpp>
#include <SDL3/SDL.h>

namespace FluidRenderer {

class Renderer {

public:
	void Initialise(SDL_Window* window);
	void ZoomCamera(float wheelDelta) noexcept;
	void MoveCamera(const std::vector<FluidSolver::Particle>& particles, bool later);
	void FollowNewestParticle() noexcept;
	void RequestResize() noexcept;
	void RenderFrame(const std::vector<FluidSolver::Particle>& particleSnapshot, double simulationTime);
	void Cleanup();

private:
	void CreateInstance();
	void SetupDebugMessenger();
	void CreateSurface();
	void PickPhysicalDevice();
	void CreateLogicalDevice();
	void CreateSwapChain();
	void CreateImageViews();

	void CreateEarthTexture();
	void CreateGraphicsPipeline();
	void CreateParticlePipeline();
	void CreateCommandResources();
	void InitialiseImGuiVulkan();
	std::size_t UpdateParticleBuffer(const std::vector<FluidSolver::Particle>& particleSnapshot, double originX, double originY, double originZ);
	void RecreateSwapChain();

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
	uint32_t queueFamilyIndex_ = 0;
	bool deviceInitialized_ = false;
	bool imguiContextCreated_ = false;
	bool resizeRequested_ = false;

	vk::raii::DescriptorSetLayout textureSetLayout_ = nullptr;
	vk::raii::PipelineLayout pipelineLayout_ = nullptr;
	vk::raii::Pipeline graphicsPipeline_ = nullptr;
	vk::raii::Pipeline particlePipeline_ = nullptr;
	vk::raii::CommandPool commandPool_ = nullptr;
	vk::raii::CommandBuffer commandBuffer_ = nullptr;
	vk::raii::Semaphore imageAvailable_ = nullptr;
	vk::raii::Semaphore renderFinished_ = nullptr;
	vk::raii::Fence frameFence_ = nullptr;

	vk::raii::DeviceMemory earthTextureMemory_ = nullptr;
	vk::raii::Image earthTexture_ = nullptr;
	vk::raii::ImageView earthTextureView_ = nullptr;
	vk::raii::Sampler earthTextureSampler_ = nullptr;
	vk::raii::DescriptorPool textureDescriptorPool_ = nullptr;
	vk::raii::DescriptorSet textureDescriptorSet_ = nullptr;
	vk::raii::Buffer particleBuffer_ = nullptr;
	vk::raii::DeviceMemory particleBufferMemory_ = nullptr;
	void* mappedParticleBuffer_ = nullptr;
	std::size_t particleBufferCapacity_ = 0;
	float planeHalfDepth_ = 0.0f;
	float maxPointSize_ = 10.0f;
	float cameraZoom_ = 1.0f;
	ParticleCamera particleCamera_;
};


} // namespace FluidRenderer
