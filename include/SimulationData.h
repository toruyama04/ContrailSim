#ifndef FLUIDSOLVER_INCLUDE_SIMULATIONDATA_H_
#define FLUIDSOLVER_INCLUDE_SIMULATIONDATA_H_

#include <glm/vec2.hpp>

namespace FluidSolver {

// Holds the data to pass between the simulation and renderthread
class FluidSimulationData {

public:
	struct latlon {
		float lat;
		float lon;
	};


private:
	latlon origin_;
	latlon destination_;

};


} // namespace FLUIDSOLVER_INCLUDE_SIMULATIONDATA_H_

#endif // FLUIDSOLVER_INCLUDE_SIMULATIONDATA_H_