#pragma once

#include "RTypes.h"
#include <optional>
#include <vector>

#ifndef __EMSCRIPTEN__
#include "btBulletCollisionCommon.h"
#else
// Stub minimal Bullet classes for WASM if not linking Bullet yet,
// or include the Emscripten port headers if available.
// Assuming we are linking against Bullet (as per CMakeLists.txt), we should use the real headers.
// However, if the include path is tricky, we might need adjustments.
// For now, let's try to include the real header, assuming -I paths are correct.
#include "btBulletCollisionCommon.h"
#endif

// Guard against Windows macros
#undef min
#undef max

_NAMESPACE_REALSPACE2_BEGIN

class BulletCollision
{
public:
	BulletCollision();

	// Types
	using IndexType = u16;

	// Building
	void SetTotalCounts(size_t VertexCount, size_t IndexCount);
	void AddTriangles(v3* Vertices, size_t VertexCount,
		IndexType* Indices, size_t IndexCount);
	void Build();
	void Clear();

	// Query
	bool Pick(const v3& Src, const v3& Dest,
		v3* Hit = nullptr, v3* Normal = nullptr);
	bool CheckCylinder(const v3& Src, const v3& Dest,
		float Radius, float Height,
		v3* Hit = nullptr, v3* Normal = nullptr);
	bool CheckSphere(const v3& Src, const v3& Dest,
		float Radius,
		v3* Hit = nullptr, v3* Normal = nullptr);

private:
	std::vector<v3> Vertices;
	std::vector<BulletCollision::IndexType> Indices;

	btDefaultCollisionConfiguration Configuration;
	btCollisionDispatcher Dispatcher;
	btDbvtBroadphase Broadphase;
	btCollisionWorld World;

	btTriangleIndexVertexArray Triangles;
	// The btBvhTriangleMeshShape holds pointers to the btTriangleIndexVertexArray,
	// so the mesh interface must outlive the shape.
	// We use optional to delay construction until Build().
	std::optional<btBvhTriangleMeshShape> Mesh;
	btCollisionObject Object;
};

_NAMESPACE_REALSPACE2_END
