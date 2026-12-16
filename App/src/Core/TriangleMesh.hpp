#pragma once
#include "pch.h"

typedef Diligent::float3 float3;
typedef Diligent::float4 float4;
typedef Diligent::float4x4 float4x4;

struct TriangleMesh {
	std::vector<float> vertices;
	std::vector<unsigned int> indices;

	size_t vertexCount() const noexcept { return vertices.size() / 3; }
	size_t faceCount()   const noexcept { return indices.size() / 3; }
	bool   empty()        const noexcept { return vertices.size() < 9 || indices.size() < 3; }

	float3 vertex(size_t idx) const noexcept {
		const size_t base = idx * 3;
		return float3{ vertices[base], vertices[base + 1], vertices[base + 2] };
	}

	void setVertex(size_t idx, float3 newVertex) {
		const size_t base = idx * 3;
		vertices[base    ] = newVertex.x;
		vertices[base + 1] = newVertex.y;
		vertices[base + 2] = newVertex.z;
	}
};

inline float3 transformPoint(const float3& p, const float4x4& m) noexcept {
	const float4 r = float4{ p.x, p.y, p.z, 1.0f } * m;
	return float3{ r.x, r.y, r.z };
}

inline TriangleMesh transformMesh(TriangleMesh mesh, const float4x4& m) noexcept {
	size_t vc = mesh.vertexCount();
	for (size_t i = 0; i < vc; i++) {
		mesh.setVertex(i, transformPoint(mesh.vertex(i), m));
	}
	return mesh;
}

inline std::array<float3, 3> getTriangleVertices(const TriangleMesh& mesh, size_t faceidx) noexcept {
	const size_t base = faceidx * 3;
	return { mesh.vertex(mesh.indices[base]),
			 mesh.vertex(mesh.indices[base + 1]),
			 mesh.vertex(mesh.indices[base + 2])
	};
}

inline std::array<float3, 3> getTransformedTriangle(const TriangleMesh& mesh, const float4x4& tr, size_t faceidx) noexcept {
	const auto tri = getTriangleVertices(mesh, faceidx);
	return { transformPoint(tri[0], tr),
			 transformPoint(tri[1], tr),
			 transformPoint(tri[2], tr)
	};
}

float3 boundingBoxCenter(const TriangleMesh& mesh) noexcept {
	const size_t vc = mesh.vertexCount();
	if (vc == 0) return { 0.0, 0.0, 0.0 };

	float xmin = mesh.vertex(0).x;
	float xmax = xmin;
	float ymin = mesh.vertex(0).y;
	float ymax = ymin;
	float zmin = mesh.vertex(0).z;
	float zmax = zmin;

	float x, y, z;
	for (size_t vi = 1; vi < vc; vi++) {
		x = mesh.vertex(vi).x;
		y = mesh.vertex(vi).y;
		z = mesh.vertex(vi).z;
		xmin = std::min(xmin, x);
		xmax = std::max(xmax, x);
		ymin = std::min(ymin, y);
		ymax = std::max(ymax, y);
		zmin = std::min(zmin, z);
		zmax = std::max(zmax, z);
	}

	return { (xmin + xmax) / 2.f,
			 (ymin + ymax) / 2.f,
			 (zmin + zmax) / 2.f
	};
}

float3 boundingBoxCenter(const TriangleMesh& mesh, const float4x4& tr) noexcept {
	const size_t vc = mesh.vertexCount();
	if (vc == 0) return { 0.0, 0.0, 0.0 };

	float xmin = transformPoint(mesh.vertex(0), tr).x;
	float xmax = xmin;
	float ymin = transformPoint(mesh.vertex(0), tr).y;
	float ymax = ymin;
	float zmin = transformPoint(mesh.vertex(0), tr).z;
	float zmax = zmin;

	float x, y, z;
	for (size_t vi = 1; vi < vc; vi++) {
		x = transformPoint(mesh.vertex(0), tr).x;
		y = transformPoint(mesh.vertex(0), tr).y;
		z = transformPoint(mesh.vertex(0), tr).z;
		xmin = std::min(xmin, x);
		xmax = std::max(xmax, x);
		ymin = std::min(ymin, y);
		ymax = std::max(ymax, y);
		zmin = std::min(zmin, z);
		zmax = std::max(zmax, z);
	}

	return { (xmin + xmax) / 2.f,
			 (ymin + ymax) / 2.f,
			 (zmin + zmax) / 2.f
	};
}

inline double boundingBoxSizeZ(const TriangleMesh& mesh, const float4x4& tr) noexcept {
	const size_t vc = mesh.vertexCount();
	if (vc == 0) return 0.0;

	float zmin = transformPoint(mesh.vertex(0), tr).z;
	float zmax = zmin;

	for (size_t vi = 1; vi < vc; vi++) {
		const float z = transformPoint(mesh.vertex(vi), tr).z;
		zmin = std::min(zmin, z);
		zmax = std::max(zmax, z);
	}

	return static_cast<double>(zmax - zmin);
}
