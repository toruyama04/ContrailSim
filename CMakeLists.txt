cmake_minimum_required(VERSION 4.3.1)
project(FluidSolver LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)

# Add all external packages
find_package(Vulkan REQUIRED)
find_program(GLSLC_EXECUTABLE NAMES glslc HINTS "$ENV{VULKAN_SDK}/Bin" REQUIRED)
find_package(SDL3 CONFIG REQUIRED)
find_package(glm CONFIG REQUIRED)
find_package(Eigen3 CONFIG REQUIRED)
# find_package(OpenCL REQUIRED) will add later
find_package(OpenMP REQUIRED)
find_package(netCDFCxx CONFIG REQUIRED)

# ImGUI specific
set(IMGUI_DIR ${CMAKE_SOURCE_DIR}/external/imgui)

add_library(imgui STATIC
	${IMGUI_DIR}/imgui.cpp
	${IMGUI_DIR}/imgui_draw.cpp
	${IMGUI_DIR}/imgui_tables.cpp
	${IMGUI_DIR}/imgui_widgets.cpp
	${IMGUI_DIR}/backends/imgui_impl_vulkan.cpp
	${IMGUI_DIR}/backends/imgui_impl_sdl3.cpp)

target_include_directories(imgui PUBLIC
	${IMGUI_DIR}
	${IMGUI_DIR}/backends
)

target_link_libraries(imgui PUBLIC
	Vulkan::Vulkan
	SDL3::SDL3
)

# Main FluidSolver Project
add_executable(FluidSolver
	"src/Solver.cpp"
	"src/ParticleCamera.cpp"
	"src/SolverThread.cpp"
	"src/main.cpp"
	"src/Application.cpp"
	"src/Renderer.cpp"
	"src/SimulationData.cpp")

set(PLANE_SHADER_OUTPUT_DIR "${CMAKE_CURRENT_BINARY_DIR}/shaders")
set(PLANE_SHADER_OUTPUTS
	"${PLANE_SHADER_OUTPUT_DIR}/plane.vert.spv"
	"${PLANE_SHADER_OUTPUT_DIR}/plane.frag.spv"
	"${PLANE_SHADER_OUTPUT_DIR}/particle.vert.spv"
	"${PLANE_SHADER_OUTPUT_DIR}/particle.frag.spv")
add_custom_command(
	OUTPUT ${PLANE_SHADER_OUTPUTS}
	COMMAND ${CMAKE_COMMAND} -E make_directory "${PLANE_SHADER_OUTPUT_DIR}"
	COMMAND "${GLSLC_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/shaders/plane.vert" -o "${PLANE_SHADER_OUTPUT_DIR}/plane.vert.spv"
	COMMAND "${GLSLC_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/shaders/plane.frag" -o "${PLANE_SHADER_OUTPUT_DIR}/plane.frag.spv"
	COMMAND "${GLSLC_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/shaders/particle.vert" -o "${PLANE_SHADER_OUTPUT_DIR}/particle.vert.spv"
	COMMAND "${GLSLC_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/shaders/particle.frag" -o "${PLANE_SHADER_OUTPUT_DIR}/particle.frag.spv"
	DEPENDS
		"${CMAKE_CURRENT_SOURCE_DIR}/shaders/plane.vert"
		"${CMAKE_CURRENT_SOURCE_DIR}/shaders/plane.frag"
		"${CMAKE_CURRENT_SOURCE_DIR}/shaders/particle.vert"
		"${CMAKE_CURRENT_SOURCE_DIR}/shaders/particle.frag"
	VERBATIM)
add_custom_target(FluidSolverShaders DEPENDS ${PLANE_SHADER_OUTPUTS})
add_dependencies(FluidSolver FluidSolverShaders)

target_include_directories(FluidSolver PRIVATE
	${CMAKE_SOURCE_DIR}/include
)

target_compile_definitions(FluidSolver PRIVATE
    VULKAN_HPP_NO_CONSTRUCTORS
	FLUID_SHADER_DIR="${PLANE_SHADER_OUTPUT_DIR}"
	FLUID_EARTH_BMP="${CMAKE_CURRENT_SOURCE_DIR}/external/earth.bmp"
	FLUID_CDF_DATA="${CMAKE_CURRENT_SOURCE_DIR}/external/2019-01-01-00-00-2mins.nc"
)

target_link_libraries(FluidSolver PRIVATE
	Vulkan::Vulkan
	SDL3::SDL3
	imgui
	glm::glm
	Eigen3::Eigen
	OpenMP::OpenMP_CXX
	# opencl
	netCDF::netcdf-cxx4
)
