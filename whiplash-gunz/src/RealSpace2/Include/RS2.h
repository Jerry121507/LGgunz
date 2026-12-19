#pragma once

#include <string>
#include "Renderer.h"
#include "variant.h"
#include "RS2D3D9.h"
#ifdef _WIN32
#include "RS2Vulkan.h"
#endif
#include "VariantPolymorphism.h"

_NAMESPACE_REALSPACE2_BEGIN

class RS2
{
private:
	std::string ApplicationName;

#ifdef _WIN32
	CMLVariant<RS2D3D9, RS2Vulkan> var;
#else
	CMLVariant<RS2D3D9> var;
#endif

public:
	RS2(D3D9Tag) : var{ RS2D3D9{} } {};
#ifdef _WIN32
	template <typename... Ts>
	RS2(VulkanTag, Ts&&... Args) : var{ RS2Vulkan{std::forward<Ts>(Args)...} } {}
#endif
	RS2(const RS2&) = delete;

	void OnInvalidate();
	void OnRestore();

	bool UsingD3D9() const { return var.is_type<RS2D3D9>(); }
	bool UsingVulkan() const { 
#ifdef _WIN32
		return !UsingD3D9(); 
#else
		return false;
#endif
	}

	POLYVAR_METHOD(Create)
	POLYVAR_METHOD(Draw)

	template <typename T>
	auto& Get() { return var.get_ref<T>(); }

	static RS2& Get();

	Renderer Render;
};

inline auto& GetRS2() { return RS2::Get(); }
#ifdef _WIN32
inline auto& GetRS2Vulkan() { return GetRS2().Get<RS2Vulkan>(); }
#endif
inline Renderer& GetRenderer() { return GetRS2().Render; }

_NAMESPACE_REALSPACE2_END
