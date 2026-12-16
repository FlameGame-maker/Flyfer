///|/ Copyright (c) Prusa Research 2020 - 2023 Enrico Turri @enricoturri1966, Tomáš Mészáros @tamasmeszaros, Vojtěch Bubník @bubnikv, Lukáš Matěna @lukasmatena
///|/
///|/ PrusaSlicer is released under the terms of the AGPLv3 or higher
///|/
//Modified by GameFlame to fit Flyfer pipeline

#pragma once
#include "pch.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <numeric>
#include <utility>
#include <vector>
#include "Core/TriangleMesh.hpp"
#include "Core/ThreadPool.hpp"
#include "Core/ConvexHull.hpp"


typedef Diligent::float3 float3;
typedef Diligent::float4 float4;
typedef Diligent::float4x4 float4x4;
typedef std::function<bool(int)> RotOptimizeStatusCB;
typedef std::array<double, 2> XYRotation;

inline constexpr double PI = Diligent::PI;
inline constexpr double EPSILON = 1e-4;
inline constexpr double SCALING_FACTOR = 1e-6;
inline constexpr double POINTS_PER_UNIT_AREA = 1.0;
inline const float3 DOWN = { 0.0f, 0.0f, -1.0f };


struct Facestats {
	float3 normal{ 0.0f, 0.0f, 0.0f };
	double area = 0.0;

	explicit Facestats(const std::array<float3, 3>& triangle) noexcept {
		const float3 U = triangle[1] - triangle[0];
		const float3 V = triangle[2] - triangle[0];
		const float3 C = Diligent::cross(U, V);
		const float len = Diligent::length(C);
		if (len > 1e-12f) {
			normal = C / len;
			area = 0.5 * static_cast<double>(len);
		}
	}
};


class RotOptimizeParams {
	float m_accuracy = 1.f;
	float m_supportObjectElevation = 5.f;
	bool m_padAroundObject = false;
	float4x4  m_preTransform = float4x4::Identity();
	RotOptimizeStatusCB m_statuscb = [](int) { return true; };

public:
	RotOptimizeParams& accuracy(float a) {
		m_accuracy = a;
		return *this;
	}

	RotOptimizeParams& supportObjectElevation(float elev) {
		m_supportObjectElevation = elev;
		return *this;
	}

	RotOptimizeParams& padAroundObject(bool pad) {
		m_padAroundObject = pad;
		return *this;
	}

	RotOptimizeParams& onFloor(bool floor) {
		m_supportObjectElevation = floor ? 0.f : 5.f;
		return *this;
	}

	RotOptimizeParams& preTransform(const float4x4& tr) {
		m_preTransform = tr;
		return *this;
	}

	RotOptimizeParams& statuscb(RotOptimizeStatusCB cb) {
		m_statuscb = std::move(cb);
		return *this;
	}

	float accuracy() const noexcept { return m_accuracy; }
	float supportObjectElevation() const noexcept { return m_supportObjectElevation; }
	bool padAroundObject() const noexcept { return m_padAroundObject; }
	const float4x4& preTransform() const noexcept { return m_preTransform; }
	const RotOptimizeStatusCB& statuscb() const noexcept { return m_statuscb; }
};


template<unsigned int MAX_ITER>
struct RotfinderBoilerplate {
	static constexpr unsigned int MAX_TRIES = MAX_ITER;

	std::atomic<unsigned> status{ 0 };
	int prevStatus = 0;
	std::mutex cbMutex;
	unsigned int maxTries;
	const RotOptimizeParams& parms;
	TriangleMesh transformedMesh;
	const TriangleMesh* p_mesh = nullptr;
	ThreadPool pool;

	static bool isIdentity(const float4x4& m) noexcept {
		for (int r = 0; r < 4; ++r) {
			for (int c = 0; c < 4; ++c) {
				//r == c evaluates to elements of an identity matrix
				if (std::abs(m.m[r][c] - (r == c)) > 1e-6f) return false;
			}
		}
		return true;
	}

	RotfinderBoilerplate(const TriangleMesh& mesh, const RotOptimizeParams& p) :
		maxTries(std::max(1u, static_cast<unsigned>(p.accuracy()* static_cast<float>(MAX_TRIES)))),
		parms{ p } {
		
		if (isIdentity(p.preTransform())) {
			p_mesh = &mesh;
		} else {
			transformedMesh.indices = mesh.indices;
			const size_t vc = mesh.vertexCount();
			transformedMesh.vertices.resize(vc * 3);
			for (size_t vi = 0; vi < vc; ++vi) {
				const float3 tp = transformPoint(mesh.vertex(vi), p.preTransform());
				transformedMesh.vertices[vi * 3] = tp.x;
				transformedMesh.vertices[vi * 3 + 1] = tp.y;
				transformedMesh.vertices[vi * 3 + 2] = tp.z;
			}
			p_mesh = &transformedMesh;
		}
	}

	const TriangleMesh& mesh() const noexcept { return *p_mesh; }

	void statusfn() {
		const unsigned cur = status.fetch_add(1, std::memory_order_relaxed);
		const int      s = static_cast<int>((cur * 100u) / std::max(1u, maxTries));
		std::lock_guard<std::mutex> lk(cbMutex);
		if (s != prevStatus) {
			parms.statuscb()(s);
			prevStatus = s;
		}
	}

	bool stopcond() {
		std::lock_guard<std::mutex> lk(cbMutex);
		return !parms.statuscb()(-1);
	}
};


template<class T>
inline T scaled(double v) noexcept {
	return static_cast<T>(std::llround(v / SCALING_FACTOR));
}

inline double unscaled(std::int_fast64_t v) noexcept {
	return static_cast<double>(v) * SCALING_FACTOR;
}

template<class T, class AccessFn>
inline T sumScore(AccessFn&& accessfn, size_t facecount, ThreadPool* pool) {
	const T initv = 0;
	std::function<T(T, T)> mergefn = [](T a, T b) { return a + b; };

	if (pool) {
		return pool->parallelReduce(size_t(0), facecount, initv, mergefn, std::forward<AccessFn>(accessfn));
	}

	T acc = initv;
	for (size_t i = 0; i < facecount; ++i) acc = mergefn(acc, accessfn(i));
	return acc;
}

inline double getMisalignmentScore(const TriangleMesh& mesh, const float4x4& tr, ThreadPool* pool) {
	const size_t facecount = mesh.faceCount();
	if (mesh.empty() || facecount == 0) return std::numeric_limits<double>::quiet_NaN();

	std::function<double(size_t)> accessfn = [&mesh, &tr](size_t fi) {
		const Facestats fc{ getTransformedTriangle(mesh, tr, fi) };
		const double score = fc.area
			* (std::abs(static_cast<double>(fc.normal.x))
				+ std::abs(static_cast<double>(fc.normal.y))
				+ std::abs(static_cast<double>(fc.normal.z)));
		return scaled<std::int_fast64_t>(score);
	};

	const double S = unscaled(sumScore<std::int_fast64_t>(accessfn, facecount, pool));
	return S / static_cast<double>(facecount);
}

inline double getSupportednessScore(const Facestats& fc) noexcept {
	if (fc.area <= 0.0) return 0.0;

	const float cosphi = std::clamp(Diligent::dot(fc.normal, DOWN), -1.f, 1.f);
	float phi = 1.f - std::acos(cosphi) / static_cast<float>(PI);
	phi = phi * phi * phi;

	return std::sqrt(fc.area) * POINTS_PER_UNIT_AREA * static_cast<double>(phi);
}

inline double getSupportednessScore(const TriangleMesh& mesh, const float4x4& tr, ThreadPool* pool) {
	const size_t facecount = mesh.faceCount();
	if (mesh.empty() || facecount == 0) return std::numeric_limits<double>::quiet_NaN();

	std::function<double(size_t)> accessfn = [&mesh, &tr](size_t fi) {
		const Facestats fc{ getTransformedTriangle(mesh, tr, fi) };
		return scaled<std::int_fast64_t>(getSupportednessScore(fc));
	};

	const double S = unscaled(sumScore<std::int_fast64_t>(accessfn, facecount, pool));
	return S / static_cast<double>(facecount);
}

inline float findGroundLevel(const TriangleMesh& mesh, const float4x4& tr, ThreadPool* pool) {
	const size_t vsize = mesh.vertexCount();
	std::function<float(float, float)> minfn = [](float a, float b) { return std::min(a, b); };
	std::function<float(size_t)> accessfn = [&mesh, &tr](size_t vi) {
		return transformPoint(mesh.vertex(vi), tr).z;
		};

	constexpr float zmin = std::numeric_limits<float>::max();
	if (pool) {
		return pool->parallelReduce(size_t(0), vsize, zmin, minfn, accessfn);
	}

	float acc = zmin;
	for (size_t vi = 0; vi < vsize; ++vi) acc = minfn(acc, accessfn(vi));
	return acc;
}

inline double getSupportednessOnfloorScore(const TriangleMesh& mesh, const float4x4& tr, ThreadPool* pool) {
	const size_t facecount = mesh.faceCount();
	if (mesh.empty() || facecount == 0) return std::numeric_limits<double>::quiet_NaN();

	const float zmin = findGroundLevel(mesh, tr, pool);
	const float zlvl = zmin + 0.1f;

	std::function<double(size_t)> accessfn = [&mesh, &tr, zlvl](size_t fi) {
		const auto      tri = getTransformedTriangle(mesh, tr, fi);
		const Facestats fc{ tri };

		if (tri[0].z <= zlvl && tri[1].z <= zlvl && tri[2].z <= zlvl)
			return scaled<std::int_fast64_t>(-2.0 * fc.area * POINTS_PER_UNIT_AREA);

		return scaled<std::int_fast64_t>(getSupportednessScore(fc));
		};

	const double S = unscaled(sumScore<std::int_fast64_t>(accessfn, facecount, pool));
	return S / static_cast<double>(facecount);
}

//Row-vector convention (v * M): apply RotationX(rot[0]) first, then RotationY(rot[1]).
inline float4x4 toTransform(const XYRotation& rot) noexcept {
	return float4x4::RotationX(static_cast<float>(rot[0]))
		 * float4x4::RotationY(static_cast<float>(rot[1]));
}

//Detect Diligent RotationX / RotationY sign conventions once so normalToRotationXY
//always yields (rx, ry) satisfying normal * to_transform({rx, ry}) == DOWN.
inline std::pair<double, double> rotationSignsXY() noexcept {
	const float3 rxTest = transformPoint(float3{ 0.0f, 1.0f, 0.0f }, float4x4::RotationX(static_cast<float>(PI * 0.5)));
	const float3 ryTest = transformPoint(float3{ 0.0f, 0.0f, 1.0f }, float4x4::RotationY(static_cast<float>(PI * 0.5)));
	return { rxTest.z >= 0.f ? 1.0 : -1.0, ryTest.x >= 0.f ? 1.0 : -1.0 };
}

inline XYRotation normalToRotationXY(const Diligent::float3& n) noexcept {
	const float len = Diligent::length(n);
	if (len <= 1e-12f) return { 0.0, 0.0 };

	const double nx = static_cast<double>(n.x) / static_cast<double>(len);
	const double ny = static_cast<double>(n.y) / static_cast<double>(len);
	const double nz = static_cast<double>(n.z) / static_cast<double>(len);

	static const std::pair<double, double> s = rotationSignsXY();

	const double r = std::sqrt(ny * ny + nz * nz);
	if (r < 1e-12) {
		//Normal is aligned with +-X axis
		return { 0.0, std::atan2(s.second * nx, 0.0) };
	}

	const double rx = std::atan2(-s.first * ny, -nz);
	const double ry = std::atan2(s.second * nx, r);
	return { rx, ry };
}

inline bool isOnFloor(const RotOptimizeParams& params) noexcept {
	return static_cast<double>(params.supportObjectElevation()) < EPSILON || params.padAroundObject();
}


//-----------------------------------------------------------------------------
//Candidate selection & optimization
//-----------------------------------------------------------------------------
inline std::vector<XYRotation> getCHullRotations(const TriangleMesh& mesh, size_t max_count) {
	const TriangleMesh chull = convexHull3D(mesh);
	if (chull.empty()) return {};

	const double areaThreshold = convexHull2DArea(chull) / 1000.0;
	const size_t facecount = chull.faceCount();

	struct RotArea {
		XYRotation rot;
		double area;
	};

	std::vector<RotArea> inputs;
	inputs.reserve(facecount);

	std::function<bool(const RotArea&, const RotArea&)> rotcmp = [](const RotArea& r1, const RotArea& r2) {
		const double xdiff = r1.rot[0] - r2.rot[0];
		const double ydiff = r1.rot[1] - r2.rot[1];
		return std::abs(xdiff) < EPSILON ? ydiff < 0.0 : xdiff < 0.0;
		};

	std::function<bool(const XYRotation&, const XYRotation&)> eqcmp = [](const XYRotation& r1, const XYRotation& r2) {
		const double xdiff = r1[0] - r2[0];
		const double ydiff = r1[1] - r2[1];
		return std::abs(xdiff) < EPSILON && std::abs(ydiff) < EPSILON;
	};

	for (size_t fi = 0; fi < facecount; ++fi) {
		const Facestats fc{ getTriangleVertices(chull, fi) };
		if (fc.area > areaThreshold) {
			const XYRotation rot = normalToRotationXY(fc.normal);
			const RotArea ra{ rot, fc.area };

			auto it = std::lower_bound(inputs.begin(), inputs.end(), ra, rotcmp);
			if (it == inputs.end() || !eqcmp(it->rot, rot)) {
				inputs.insert(it, ra);
			}
		}
	}

	if (!max_count) max_count = inputs.size();
	std::sort(inputs.begin(), inputs.end(),
		[](const RotArea& ra, const RotArea& rb) { return ra.area > rb.area; }
	);

	const size_t keep = std::min(max_count, inputs.size());
	std::vector<XYRotation> ret;
	ret.reserve(keep);
	for (size_t i = 0; i < keep; ++i) ret.emplace_back(inputs[i].rot);

	return ret;
}

template<class Fn, class StopCond>
inline XYRotation findMinScore(Fn&& fn, const std::vector<XYRotation>& inputs, StopCond&& stopfn, ThreadPool* pool) {
	if (inputs.empty()) return { 0.0, 0.0 };

	const size_t dist = inputs.size();
	std::vector<double> scores(dist, std::numeric_limits<double>::max());

	std::function<void(size_t, size_t)> evalRange = [&stopfn, &scores, &fn, &inputs](size_t from, size_t to) {
		for (size_t i = from; i < to; ++i) {
			if (stopfn()) return;
			scores[i] = fn(inputs[i]);
		}
		};

	if (pool && dist > 1) {
		pool->parallelFor(size_t(0), dist, evalRange, size_t(1));
	} else {
		evalRange(size_t(0), dist);
	}

	const auto it = std::min_element(scores.begin(), scores.end());
	if (it != scores.end()) {
		return inputs[static_cast<size_t>(std::distance(scores.begin(), it))];
	}
	return { 0.0, 0.0 };
}

template<class ObjFn, class StopCond>
inline XYRotation optimizeBruteforce2D(ObjFn&& objfn, StopCond&& stopcond, unsigned maxTries, bool maximize) {
	const size_t gridsize = std::max<size_t>(1, static_cast<size_t>(std::sqrt(static_cast<double>(maxTries))));
	const double lb = -PI;
	const double ub = PI;
	const double step = (ub - lb) / static_cast<double>(gridsize);

	XYRotation bestRot = { 0.0, 0.0 };
	double bestScore = maximize ? std::numeric_limits<double>::lowest() : std::numeric_limits<double>::max();

	std::function<bool(double, double)> accept = [maximize](double candidate, double current) {
		return maximize ? (candidate > current) : (candidate < current);
	};

	unsigned iter = 0;
	for (size_t ix = 0; ix < gridsize && iter < maxTries; ++ix) {
		const double rx = lb + (static_cast<double>(ix) + 0.5) * step;
		for (size_t iy = 0; iy < gridsize && iter < maxTries; ++iy, ++iter) {
			if (stopcond()) return bestRot;

			const XYRotation rot{ rx, lb + (static_cast<double>(iy) + 0.5) * step };
			const double     score = objfn(rot);
			if (!std::isnan(score) && accept(score, bestScore)) {
				bestScore = score;
				bestRot = rot;
			}
		}
	}

	return bestRot;
}


//Find the (X, Y) Euler rotation in radians that maximizes face misalignment from the X, Y and Z coordinate planes.
inline Diligent::double2 findBestMisalignmentRotation(const TriangleMesh& mesh, const RotOptimizeParams& params = {}) {
	if (mesh.empty()) return { 0.0, 0.0 };

	RotfinderBoilerplate<1000> bp{ mesh, params };

	const XYRotation best = optimizeBruteforce2D(
		[&bp](const XYRotation& rot) {
			bp.statusfn();
			return getMisalignmentScore(bp.mesh(), toTransform(rot), &bp.pool);
		},
		[&bp] { return bp.stopcond(); },
		bp.maxTries,
		true
	);

	return Diligent::double2{ best[0], best[1] };
}

//Find the (X, Y) Euler rotation in radians that minimizes required SLA supports.
inline Diligent::double2 findLeastSupportsRotation(const TriangleMesh& mesh, const RotOptimizeParams& params = {}) {
	if (mesh.empty()) return { 0.0, 0.0 };

	RotfinderBoilerplate<1000> bp{ mesh, params };
	XYRotation rot{ 0.0, 0.0 };

	if (isOnFloor(params)) {
		const std::vector<XYRotation> inputs =
			getCHullRotations(bp.mesh(), bp.maxTries);
		bp.maxTries = std::max(1u, static_cast<unsigned int>(inputs.size()));

		const bool parallelize_candidates = inputs.size() > 1;
		auto objfn = [&bp, parallelize_candidates](const XYRotation& r) {
			bp.statusfn();
			return getSupportednessOnfloorScore(
				bp.mesh(),
				toTransform(r),
				parallelize_candidates ? nullptr : &bp.pool);
			};

		rot = findMinScore(
			objfn,
			inputs,
			[&bp] { return bp.stopcond(); },
			parallelize_candidates ? &bp.pool : nullptr
		);
	} else {
		rot = optimizeBruteforce2D(
			[&bp](const XYRotation& r) {
				bp.statusfn();
				return getSupportednessOnfloorScore(bp.mesh(), toTransform(r), &bp.pool);
			},
			[&bp] { return bp.stopcond(); },
			bp.maxTries,
			false);
	}

	return Diligent::double2{ rot[0], rot[1] };
}

//Find the (X, Y) Euler rotation in radians that minimizes printed Z height.
inline Diligent::double2 findMinHeightRotation(const TriangleMesh& mesh, const RotOptimizeParams& params = {}) {
	if (mesh.empty()) return { 0.0, 0.0 };

	RotfinderBoilerplate<1000> bp{ mesh, params };

	const TriangleMesh chull = convexHull3D(bp.mesh());
	if (chull.empty()) return { 0.0, 0.0 };

	std::vector<XYRotation> inputs;
	inputs.reserve(chull.faceCount());

	std::function<bool(const XYRotation&, const XYRotation&)> rotcmp = [](const XYRotation& r1, const XYRotation& r2) {
		const double xdiff = r1[0] - r2[0];
		const double ydiff = r1[1] - r2[1];
		return std::abs(xdiff) < EPSILON ? ydiff < 0.0 : xdiff < 0.0;
		};

	std::function<bool(const XYRotation&, const XYRotation&)> eqcmp = [](const XYRotation& r1, const XYRotation& r2) {
		const double xdiff = r1[0] - r2[0];
		const double ydiff = r1[1] - r2[1];
		return std::abs(xdiff) < EPSILON && std::abs(ydiff) < EPSILON;
		};

	for (size_t fi = 0; fi < chull.faceCount(); ++fi) {
		const Facestats  fc{ getTriangleVertices(chull, fi) };
		const XYRotation rot = normalToRotationXY(fc.normal);

		auto it = std::lower_bound(inputs.begin(), inputs.end(), rot, rotcmp);
		if (it == inputs.end() || !eqcmp(*it, rot)) {
			inputs.insert(it, rot);
		}
	}

	bp.maxTries = std::max(1u, static_cast<unsigned int>(inputs.size()));

	auto objfn = [&bp, &chull](const XYRotation& r) {
		bp.statusfn();
		return boundingBoxSizeZ(chull, toTransform(r));
		};

	const XYRotation rot = findMinScore(
		objfn,
		inputs,
		[&bp] { return bp.stopcond(); },
		&bp.pool
	);

	return Diligent::double2{ rot[0], rot[1] };
}
