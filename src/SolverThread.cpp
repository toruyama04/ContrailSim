#include "SolverThread.h"

#include <chrono>
#include <stdexcept>
#include <thread>

namespace FluidSolverThread {

// Runs the SolverLoop with a self stopping token 
void SolverThread::Start() { 
	worker_ = std::jthread([this](std::stop_token stopToken) {
		SolverLoop(stopToken);
	});
}

void SolverThread::Stop() {
	if (!worker_.joinable()) {
		return;
	}

	worker_.request_stop();
	wakeCondition_.notify_all();
	worker_.join();
}

void SolverThread::ToggleRunning() noexcept {
	running_.store(!running_.load(std::memory_order_relaxed), std::memory_order_relaxed);
	wakeCondition_.notify_all();
}

void SolverThread::ToggleFastMode() noexcept {
	fastMode_.store(!fastMode_.load(std::memory_order_relaxed), std::memory_order_relaxed);
	wakeCondition_.notify_all();
}


double SolverThread::GetSimulationTime() const noexcept {
	return solver_.GetSimulationTime();
}

std::shared_ptr<const std::vector<FluidSolver::ParticlePosition>> SolverThread::GetLatestParticleSnapshot() const noexcept {
	return solver_.GetLatestParticleSnapshot();
}

void SolverThread::SolverLoop(std::stop_token stopToken) {
	constexpr double simulationStepSeconds = 1.0;
	constexpr double normalTimeScale = 1.0;
	constexpr double fastTimeScale = 500.0;
	// Each step advances one simulated second; fast mode schedules those steps ten times faster.
	const std::chrono::duration<double> simulationStep(simulationStepSeconds);

	while (!stopToken.stop_requested()) {
		std::unique_lock lock(waitMutex_);
		wakeCondition_.wait(lock, stopToken, [this] {
			return running_.load(std::memory_order_relaxed);
		});
		if (stopToken.stop_requested()) {
			return;
		}

		lock.unlock();
		while (running_.load(std::memory_order_relaxed) && !stopToken.stop_requested()) {
			const auto intervalStart = std::chrono::steady_clock::now();
			const double timeScale = fastMode_.load(std::memory_order_relaxed) ? fastTimeScale : normalTimeScale;
			const std::chrono::duration<double> wallStep(simulationStepSeconds / timeScale);
			solver_.Step(simulationStep);
			const auto deadline = intervalStart + std::chrono::duration_cast<std::chrono::steady_clock::duration>(wallStep);
			lock.lock();
			wakeCondition_.wait_until(lock, stopToken, deadline, [this] {
				return !running_.load(std::memory_order_relaxed);
			});
			const bool shouldRun = running_.load(std::memory_order_relaxed);
			lock.unlock();
			if (!shouldRun || stopToken.stop_requested()) {
				break;
			}
		}
	}
}
} // namespace FluidSolverThread
