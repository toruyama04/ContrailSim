#include "SolverThread.h"

#include "SimulationData.h"

#include <chrono>
#include <stdexcept>
#include <iostream>
#include <thread>
#include <algorithm>

namespace FluidSolverThread {

	// Runs the SolverLoop with a self stopping token 
	void SolverThread::Start() {
		worker_ = std::jthread([this](std::stop_token stopToken) {
			try {
				SolverLoop(stopToken);
			}
			catch (const std::exception& error) {
				running_.store(false, std::memory_order_relaxed);
				std::cerr << "Simulation stopped: " << error.what() << '\n';
			}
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

	bool SolverThread::IsRunning() const noexcept {
		return running_.load(std::memory_order_relaxed);
	}

	void SolverThread::ToggleFastMode() noexcept {
		fastMode_.store(!fastMode_.load(std::memory_order_relaxed), std::memory_order_relaxed);
		wakeCondition_.notify_all();
	}

	double SolverThread::GetSimulationTime() const noexcept {
		return solver_.GetSimulationTime();
	}

	std::shared_ptr<const std::vector<FluidSolver::Particle>> SolverThread::GetLatestParticleSnapshot() const noexcept {
		return solver_.GetLatestParticleSnapshot();
	}

	void SolverThread::SolverLoop(std::stop_token stopToken) {
		constexpr double simulationStepSeconds = 1.0;
		constexpr double fastTimeScale = 1000; // during fast mode, we run 50s per real second

		const std::chrono::duration<double> simulationStep(simulationStepSeconds);

		while (!stopToken.stop_requested()) {
			std::unique_lock lock(waitMutex_);
			wakeCondition_.wait(lock, stopToken, [this] {
				return running_.load(std::memory_order_relaxed); // sim starts paused so will stall here
				});
			if (stopToken.stop_requested()) {
				return;
			}

			lock.unlock();
			bool finished = false;
			while (running_.load(std::memory_order_relaxed) && !stopToken.stop_requested()) {
				const auto intervalStart = std::chrono::steady_clock::now();
				const double timeScale = fastMode_.load(std::memory_order_relaxed) ? fastTimeScale : 1.0;

				const std::chrono::duration<double> wallStep(simulationStepSeconds / timeScale);

				const double endTime = FluidSolver::simParam.cruiseTime + 6.5 * 3600.0;
				const double remaining = endTime - solver_.GetSimulationTime();

				if (finished || remaining <= 0.0) {
					running_.store(false, std::memory_order_relaxed);
					break;
				}

				// Shorten the final step so the simulation stops at endTime.
				solver_.Step(std::chrono::duration<double>(std::min(simulationStepSeconds, remaining)));

				const auto snapshot = solver_.GetLatestParticleSnapshot();

				const bool allExtinguished =
					solver_.GetSimulationTime() >= FluidSolver::simParam.cruiseTime &&
					!snapshot->empty() &&
					std::all_of(snapshot->begin(), snapshot->end(),
						[](const FluidSolver::Particle& p) {
							return p.state == FluidSolver::ParticleState::Extinguished;
						});

				if (allExtinguished || remaining <= simulationStepSeconds) {
					finished = true;
					running_.store(false, std::memory_order_relaxed);

					const std::size_t entered = solver_.getNetWarmed();
					const std::size_t total = snapshot->size();
					const double percentage = 100.0 * static_cast<double>(entered) / total;
					double contrail_alive_time_sum = 0.0;
					for (std::size_t i = 0; i < solver_.getParticleNum(); ++i) {
						contrail_alive_time_sum += solver_.getParticleAlive(i);
					}

					std::cout << "Entered mature phase: " << entered << " / " << total << " (" << percentage << "%)" << std::endl;
					std::cout << "Total contrail alive time: " << contrail_alive_time_sum << "\n";
					break;
				}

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
