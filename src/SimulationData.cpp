#include "SimulationData.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <stdexcept>

namespace FluidSolver {

namespace {
auto routeSampler(FluidSimulationData::latlon start, FluidSimulationData::latlon end) {
	const auto deg2rad = [](double degrees) {
		return degrees * std::numbers::pi_v<double> / 180.0;
	};
	// just found the method of great circle naviationg from wikipedia
	const double lat1 = deg2rad(start.lat);
	const double lon1 = deg2rad(start.lon);
	const double lat2 = deg2rad(end.lat);
	const double lon2 = deg2rad(end.lon);
	const double dlon = lon2 - lon1;

	const double alpha1 = std::atan2(std::cos(lat2) * std::sin(dlon), std::cos(lat1) * std::sin(lat2) - std::sin(lat1) * std::cos(lat2) * std::cos(dlon));

	const double y = std::sqrt(std::pow(std::cos(lat1) * std::sin(lat2) - std::sin(lat1) * std::cos(lat2) * std::cos(dlon), 2) + std::pow(std::cos(lat2) * std::sin(dlon), 2));
	const double x = std::sin(lat1) * std::sin(lat2) + std::cos(lat1) * std::cos(lat2) * std::cos(dlon);
	const double sigma12 = std::atan2(y, x);

	const double alpha0 = std::atan2(std::sin(alpha1) * std::cos(lat1), std::sqrt(std::pow(std::cos(alpha1), 2) + std::pow(std::sin(alpha1) * std::sin(lat1), 2)));
	const double sigma01 = std::atan2(std::tan(lat1), std::cos(alpha1));
	const double lambda01 = std::atan2(std::sin(alpha0) * std::sin(sigma01), std::cos(sigma01));
	const double lambda0 = lon1 - lambda01;

	return [sigma01, sigma12, alpha0, lambda0](double fraction) {
		const double sigma = sigma01 + fraction * sigma12;
		const double phi = std::atan2(std::cos(alpha0) * std::sin(sigma), std::sqrt(std::pow(std::cos(sigma), 2) + std::pow(std::sin(alpha0) * std::sin(sigma), 2)));
		const double lon = lambda0 + std::atan2(std::sin(alpha0) * std::sin(sigma), std::cos(sigma));
		return FluidSimulationData::latlon{ phi * 180.0 / std::numbers::pi_v<double>, lon * 180.0 / std::numbers::pi_v<double> };
	};
}
}

void FluidSimulationData::setupSimData() {

	std::vector<double> fractions;
	fractions.reserve(waypointNum + 1);
	for (std::size_t i = 0; i <= waypointNum; ++i) {
		fractions.push_back(
			static_cast<double>(i) / static_cast<double>(waypointNum));
	}
	particle_latlon_ = calcWaypoints(origin_, destination_, fractions);
}

FluidSimulationData::latlon FluidSimulationData::calcRouteCenter(latlon start, latlon end, double fraction) {
	return routeSampler(start, end)(std::clamp(fraction, 0.0, 1.0));
}

std::vector<FluidSimulationData::latlon> FluidSimulationData::calcWaypoints(latlon start, latlon end, const std::vector<double>& fractions) {
	std::vector<latlon> waypoints;
	waypoints.reserve(fractions.size() * 2);
	const auto waypointAtFraction = routeSampler(start, end);

	constexpr double nearbyFraction = 1e-6;

	// we aren't storing the actual waypoint but storing waypoints either side of it (where the engines would be)
	for (const double fraction : fractions) {
		const auto center = waypointAtFraction(fraction);
		
		// estimate direction of waypoint by finding waypoints just before and after
		const auto before = waypointAtFraction(std::max(0.0, fraction - nearbyFraction));
		const auto after = waypointAtFraction(std::min(1.0, fraction + nearbyFraction));
		const double centerLatitude = deg2rad(center.lat);
		const double beforeLatitude = deg2rad(before.lat);
		const double afterLatitude = deg2rad(after.lat);
		const double dir = std::atan2(std::sin(deg2rad(after.lon - before.lon)) * std::cos(afterLatitude), std::cos(beforeLatitude) * std::sin(afterLatitude) - std::sin(beforeLatitude) * std::cos(afterLatitude) * std::cos(deg2rad(after.lon - before.lon)));

		// lambda to add waypoints left and right from centre
		const auto addOffsetWaypoint = [&](double crossTrackMeters) {
			const double perpdir = dir + (crossTrackMeters < 0.0 ? -1.0 : 1.0) * std::numbers::pi_v<double> / 2.0;
			const double angularD = std::abs(crossTrackMeters) / simParam.earthR;
			const double offsetLatitude = std::asin(std::sin(centerLatitude) * std::cos(angularD) + std::cos(centerLatitude) * std::sin(angularD) * std::cos(perpdir));
			const double offsetLongitude = deg2rad(center.lon) + std::atan2(std::sin(perpdir) * std::sin(angularD) * std::cos(centerLatitude), std::cos(angularD) - std::sin(centerLatitude) * std::sin(offsetLatitude));
			waypoints.push_back({ offsetLatitude * 180.0 / std::numbers::pi_v<double>, offsetLongitude * 180.0 / std::numbers::pi_v<double> });
		};
		// using lambda to offset the waypoints
		addOffsetWaypoint(-simParam.wingspan / 2.0);
		addOffsetWaypoint(simParam.wingspan / 2.0);
	}

	return waypoints;
}

// helper function to convert degrees to radians
double FluidSimulationData::deg2rad(double degrees) const {
	return degrees * std::numbers::pi_v<double> / 180.0;
}

} // namespace FluidSolver
