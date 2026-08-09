#ifndef FLUIDSOLVER_INCLUDE_RENDERTHREAD_H_
#define FLUIDSOLVER_INCLUDE_RENDERTHREAD_H_

#include "Renderer.h"

namespace FluidRenderThread {

class RenderThread {
public:
	void RenderLoop();

	void Initialise();

private:
	FluidRenderer::Renderer renderer_;
};


} // namespace RenderThread


#endif // FLUIDSOLVER_INCLUDE_RENDERTHREAD_H_