#include "SolverThread.h"

#include <chrono>
#include <stdexcept>

namespace FluidSolverThread {

// Runs the SolverLoop with a self stopping token 
void SolverThread::Start() { 
	if (worker_.joinable()) {
		throw std::logic_error("Solver thread is already running");
	}

	worker_ = std::jthread([this](std::stop_token stopToken) {
		SolverLoop(stopToken);
	});
}

void SolverThread::Stop() {
	if (!worker_.joinable()) {
		return;
	}

	worker_.request_stop();
	worker_.join();
}

double SolverThread::GetSimulationTime() const noexcept {
	return solver_.GetSimulationTime();
}

void SolverThread::SolverLoop(std::stop_token stopToken) {
	const std::chrono::duration<double> simulationStep(1.0 / 60.0); // placeholder dt

	while (!stopToken.stop_requested()) {
		solver_.Step(simulationStep);
	}
}

} // namespace FluidSolverThread
