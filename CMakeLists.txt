cmake_minimum_required(VERSION 4.3.1)
project(FluidSolver LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)

# find package
find_package(Vulkan REQUIRED)
find_package(SDL3 CONFIG REQUIRED)
find_package(glm CONFIG REQUIRED)
find_package(Eigen3 CONFIG REQUIRED)
# find_package(OpenCL REQUIRED) will add later
find_package(OpenMP REQUIRED)

set(IMGUI_DIR ${CMAKE_SOURCE_DIR}/external/imgui)

add_library(imgui STATIC
	${IMGUI_DIR}/imgui.cpp
	${IMGUI_DIR}/imgui_draw.cpp
	${IMGUI_DIR}/imgui_tables.cpp
	${IMGUI_DIR}/imgui_widgets.cpp
	${IMGUI_DIR}/backends/imgui_impl_vulkan.cpp
	${IMGUI_DIR}/backends/imgui_impl_sdl3.cpp
	"include/Application.h"
	"include/Renderer.h"
	"include/Solver.h"
	"include/RenderThread.h"
	"include/SimulationData.h"
	"include/SolverThread.h"
	"include/Constants.h")

target_include_directories(imgui PUBLIC
	${IMGUI_DIR}
	${IMGUI_DIR}/backends
)

target_link_libraries(imgui PUBLIC
	Vulkan::Vulkan
	SDL3::SDL3
)

add_executable(FluidSolver
	"src/Solver.cpp"
	"src/main.cpp"
	"src/Application.cpp"
	"src/RenderThread.cpp"
	"src/Renderer.cpp")

target_include_directories(FluidSolver PRIVATE
	${CMAKE_SOURCE_DIR}/include
)

target_link_libraries(FluidSolver PRIVATE
	Vulkan::Vulkan
	SDL3::SDL3
	imgui
	glm::glm
	Eigen3::Eigen
	OpenMP::OpenMP_CXX
	# opencl
)
