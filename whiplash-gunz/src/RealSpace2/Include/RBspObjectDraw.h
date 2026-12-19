#pragma once

#include "VariantPolymorphism.h"
#include "RBspObjectDrawD3D9.h"
#ifndef __EMSCRIPTEN__
#include "RBspObjectDrawVulkan.h"
#endif
#include "RNameSpace.h"
#include "RealSpace2.h"

_NAMESPACE_REALSPACE2_BEGIN

class RBspObject;

class RBspObjectDraw
{
public:
	RBspObjectDraw(GraphicsAPI API, RBspObject& bsp) {
		if (API == GraphicsAPI::D3D9)
			var.emplace<RBspObjectDrawD3D9>(RBspObjectDrawD3D9{ bsp });
#ifndef __EMSCRIPTEN__
		else if (API == GraphicsAPI::Vulkan)
			var = RBspObjectDrawVulkan{ bsp };
#endif
		else
			assert(false);
	}

	template <typename T>
	auto& Get() { return var.get_ref<T>(); }

	POLYVAR_METHOD(Init)
	POLYVAR_METHOD(Draw)
	POLYVAR_METHOD(SetLighting)
	POLYVAR_METHOD(OnInvalidate);
	POLYVAR_METHOD(OnRestore);

private:
#ifndef __EMSCRIPTEN__
	CMLVariant<CMLMonostate, RBspObjectDrawD3D9, RBspObjectDrawVulkan> var;
#else
	CMLVariant<CMLMonostate, RBspObjectDrawD3D9> var;
#endif
};

_NAMESPACE_REALSPACE2_END