#pragma once
#include "pch.h"
#include <random>
#include "Core/TriangleMesh.hpp"

typedef Diligent::double2 double2;
typedef Diligent::double3 double3;


inline double convexHull2DArea(const TriangleMesh& mesh) {
	const size_t n = mesh.vertexCount();
	if (n < 3) return 0.0;

	std::vector<double2> pts;
	pts.reserve(n);
	for (size_t i = 0; i < n; ++i) {
		const auto v = mesh.vertex(i);
		pts.emplace_back(static_cast<double>(v.x), static_cast<double>(v.y));
	}

	std::sort(pts.begin(), pts.end(), [](const double2& a, const double2& b) {
		return a.x < b.x || (a.x == b.x && a.y < b.y);
	});

	pts.erase(std::unique(pts.begin(), pts.end(), [](const double2& a, const double2& b) {
		return a.x == b.x && a.y == b.y;
	}), pts.end());

	if (pts.size() < 3) return 0.0;

	std::function<double(const double2&, const double2&, const double2&)> cross2 = [](const double2& o, const double2& a, const double2& b) {
		return (a.x - o.x) * (b.y - o.y) - (a.y - o.y) * (b.x - o.x);
	};

	std::vector<double2> hull(2 * pts.size());
	size_t k = 0;

	for (size_t i = 0; i < pts.size(); ++i) {
		while (k >= 2 && cross2(hull[k - 2], hull[k - 1], pts[i]) <= 0.0) --k;
		hull[k++] = pts[i];
	}
	for (size_t i = pts.size() - 1, t = k + 1; i > 0; --i) {
		while (k >= t && cross2(hull[k - 2], hull[k - 1], pts[i - 1]) <= 0.0) --k;
		hull[k++] = pts[i - 1];
	}
	hull.resize(k > 0 ? k - 1 : 0);

	if (hull.size() < 3) return 0.0;

	double area2 = 0.0;
	for (size_t i = 0; i < hull.size(); ++i) {
		const auto& a = hull[i];
		const auto& b = hull[(i + 1) % hull.size()];
		area2 += a.x * b.y - b.x * a.y;
	}
	return 0.5 * std::abs(area2);
}


inline TriangleMesh convexHull3DCoplanar(const std::vector<double3>& pts, size_t i0, size_t i1, const double3& normal) {
	const double3 uAxis = Diligent::normalize(pts[i1] - pts[i0]);
	const double3 vAxis = Diligent::cross(normal, uAxis);
	const double3 origin = pts[i0];

	struct ProjPt {
		double u, v;
		size_t idx;
	};

	std::vector<ProjPt> proj;
	proj.reserve(pts.size());
	for (size_t i = 0; i < pts.size(); ++i) {
		const Diligent::double3 d = pts[i] - origin;
		proj.push_back({ Diligent::dot(d, uAxis), Diligent::dot(d, vAxis), i });
	}

	std::sort(proj.begin(), proj.end(), [](const ProjPt& a, const ProjPt& b) {
		return a.u < b.u || (a.u == b.u && a.v < b.v);
	});

	std::function<double(const ProjPt&, const ProjPt&, const ProjPt&)> cross2 = [](const ProjPt& o, const ProjPt& a, const ProjPt& b) {
		return (a.u - o.u) * (b.v - o.v) - (a.v - o.v) * (b.u - o.u);
	};

	std::vector<ProjPt> hull(2 * proj.size());
	size_t k = 0;
	for (size_t i = 0; i < proj.size(); ++i) {
		while (k >= 2 && cross2(hull[k - 2], hull[k - 1], proj[i]) <= 0.0) --k;
		hull[k++] = proj[i];
	}
	for (size_t i = proj.size() - 1, t = k + 1; i > 0; --i) {
		while (k >= t && cross2(hull[k - 2], hull[k - 1], proj[i - 1]) <= 0.0) --k;
		hull[k++] = proj[i - 1];
	}
	hull.resize(k > 0 ? k - 1 : 0);

	TriangleMesh out;
	if (hull.size() < 3) return out;

	out.vertices.reserve(hull.size() * 3);
	for (const auto& hp : hull) {
		const auto& p = pts[hp.idx];
		out.vertices.push_back(static_cast<float>(p.x));
		out.vertices.push_back(static_cast<float>(p.y));
		out.vertices.push_back(static_cast<float>(p.z));
	}

	out.indices.reserve((hull.size() - 2) * 6);
	for (unsigned int i = 1; i + 1 < static_cast<unsigned int>(hull.size()); ++i) {
		out.indices.push_back(0);
		out.indices.push_back(i);
		out.indices.push_back(i + 1);

		out.indices.push_back(0);
		out.indices.push_back(i + 1);
		out.indices.push_back(i);
	}

	return out;
}

inline TriangleMesh convexHull3D(const TriangleMesh& mesh) {
	const size_t n = mesh.vertexCount();
	if (n < 3) return {};

	std::vector<Diligent::double3> pts;
	pts.reserve(n);

	double3 bmin{ std::numeric_limits<double>::max(),
				  std::numeric_limits<double>::max(),
				  std::numeric_limits<double>::max() };
	double3 bmax{ std::numeric_limits<double>::lowest(),
				  std::numeric_limits<double>::lowest(),
				  std::numeric_limits<double>::lowest() };

	std::array<size_t, 6> extIdx{};
	for (size_t i = 0; i < n; ++i) {
		const Diligent::float3 v = mesh.vertex(i);
		const double3 p{ static_cast<double>(v.x),
						 static_cast<double>(v.y),
						 static_cast<double>(v.z) };
		pts.push_back(p);

		if (p.x < bmin.x) { bmin.x = p.x; extIdx[0] = i; }
		if (p.x > bmax.x) { bmax.x = p.x; extIdx[1] = i; }
		if (p.y < bmin.y) { bmin.y = p.y; extIdx[2] = i; }
		if (p.y > bmax.y) { bmax.y = p.y; extIdx[3] = i; }
		if (p.z < bmin.z) { bmin.z = p.z; extIdx[4] = i; }
		if (p.z > bmax.z) { bmax.z = p.z; extIdx[5] = i; }
	}

	const double diag = Diligent::length(bmax - bmin);
	if (diag <= 1e-12) return {};
	const double eps = 1e-8 * diag;

	//1. Find maximally separated pair (i0, i1) among the 6 extreme points
	size_t i0 = extIdx[0], i1 = extIdx[1];
	double maxD2 = -1.0;
	for (size_t a = 0; a < 6; ++a) {
		for (size_t b = a + 1; b < 6; ++b) {
			const double3 d = pts[extIdx[b]] - pts[extIdx[a]];
			const double d2 = Diligent::dot(d, d);
			if (d2 > maxD2) {
				maxD2 = d2;
				i0 = extIdx[a];
				i1 = extIdx[b];
			}
		}
	}
	if (maxD2 <= eps * eps) return {};

	//2. Find i2 maximizing distance to line (i0, i1)
	size_t i2 = i0;
	double maxCross2 = -1.0;
	const double3 e01 = pts[i1] - pts[i0];
	const double e01_len = Diligent::length(e01);
	for (size_t i = 0; i < n; ++i) {
		if (i == i0 || i == i1) continue;
		const double3 c = Diligent::cross(e01, pts[i] - pts[i0]);
		const double c2 = Diligent::dot(c, c);
		if (c2 > maxCross2) {
			maxCross2 = c2;
			i2 = i;
		}
	}
	if (maxCross2 <= (eps * e01_len) * (eps * e01_len)) return {};

	double3 baseN = Diligent::normalize(Diligent::cross(e01, pts[i2] - pts[i0]));

	//3. Find i3 maximizing signed distance to plane (i0, i1, i2)
	size_t i3 = i0;
	double maxDist = -1.0;
	for (size_t i = 0; i < n; ++i) {
		if (i == i0 || i == i1 || i == i2) continue;
		const double dist = std::abs(Diligent::dot(pts[i] - pts[i0], baseN));
		if (dist > maxDist) {
			maxDist = dist;
			i3 = i;
		}
	}
	if (maxDist <= eps) {
		return convexHull3DCoplanar(pts, i0, i1, baseN);
	}

	//Orient (i0, i1, i2) so i3 lies strictly on the negative side
	if (Diligent::dot(pts[i3] - pts[i0], baseN) > 0.0) {
		std::swap(i1, i2);
	}

	struct HullFace {
		std::array<size_t, 3> v{};
		std::array<size_t, 3> adj{}; //neighbor across edge (v[e], v[(e+1)%3])
		double3 n{};
		double d = 0.0;
		bool alive = true;
	};

	auto makeFace = [&pts](size_t a, size_t b, size_t c, size_t adj0, size_t adj1, size_t adj2) -> HullFace {
		HullFace f;
		f.v = { a, b, c };
		f.adj = { adj0, adj1, adj2 };
		const double3 cr = Diligent::cross(pts[b] - pts[a], pts[c] - pts[a]);
		const double len = Diligent::length(cr);
		f.n = len > 1e-18 ? (cr / len) : double3{ 0.0, 0.0, 0.0 };
		f.d = Diligent::dot(f.n, pts[a]);
		return f;
	};

	std::vector<HullFace> faces;
	faces.reserve(256);
	//Initial tetrahedron faces and exact adjacency
	faces.push_back(makeFace(i0, i1, i2, 1, 2, 3)); //f0
	faces.push_back(makeFace(i0, i3, i1, 3, 2, 0)); //f1
	faces.push_back(makeFace(i1, i3, i2, 1, 3, 0)); //f2
	faces.push_back(makeFace(i2, i3, i0, 2, 1, 0)); //f3

	//Discard points inside the initial tetrahedron early
	std::vector<size_t> remaining;
	remaining.reserve(n);
	for (size_t i = 0; i < n; ++i) {
		if (i == i0 || i == i1 || i == i2 || i == i3) continue;
		bool outside = false;
		for (size_t f = 0; f < 4; ++f) {
			if (Diligent::dot(faces[f].n, pts[i]) - faces[f].d > eps) {
				outside = true;
				break;
			}
		}
		if (outside) remaining.push_back(i);
	}

	//Deterministic shuffle for expected O(N log N) incremental insertion
	std::mt19937 rng{ 42u };
	std::shuffle(remaining.begin(), remaining.end(), rng);

	struct HorizonEdge {
		size_t u = 0, v = 0;
		size_t outer_face = 0;
		size_t outer_slot = 0;
	};

	std::vector<size_t> vis_list;
	std::vector<uint8_t> is_vis;
	std::vector<HorizonEdge> horizon;
	std::vector<HorizonEdge> ordered;

	for (size_t pIdx : remaining) {
		const Diligent::double3& p = pts[pIdx];

		size_t seed = std::numeric_limits<size_t>::max();
		double bestDist = eps;
		for (size_t fi = 0; fi < faces.size(); ++fi) {
			if (!faces[fi].alive) continue;
			const double dist = Diligent::dot(faces[fi].n, p) - faces[fi].d;
			if (dist > bestDist) {
				bestDist = dist;
				seed = fi;
			}
		}
		if (seed == std::numeric_limits<size_t>::max()) continue;

		vis_list.clear();
		is_vis.assign(faces.size(), 0);
		is_vis[seed] = 1;
		vis_list.push_back(seed);

		for (size_t qi = 0; qi < vis_list.size(); ++qi) {
			const size_t fi = vis_list[qi];
			for (size_t e = 0; e < 3; ++e) {
				const size_t nb = faces[fi].adj[e];
				if (!faces[nb].alive || is_vis[nb]) continue;
				if (Diligent::dot(faces[nb].n, p) - faces[nb].d > eps) {
					is_vis[nb] = 1;
					vis_list.push_back(nb);
				}
			}
		}

		//Heal any numerical pinch where a non-visible face has >= 2 visible neighbors
		bool healed = true;
		while (healed) {
			healed = false;
			for (size_t qi = 0; qi < vis_list.size(); ++qi) {
				const size_t fi = vis_list[qi];
				for (size_t e = 0; e < 3; ++e) {
					const size_t nb = faces[fi].adj[e];
					if (!faces[nb].alive || is_vis[nb]) continue;
					int vis_nbs = 0;
					for (size_t ne = 0; ne < 3; ++ne) {
						if (is_vis[faces[nb].adj[ne]]) ++vis_nbs;
					}
					if (vis_nbs >= 2) {
						is_vis[nb] = 1;
						vis_list.push_back(nb);
						healed = true;
					}
				}
			}
		}

		// Extract boundary horizon edges
		horizon.clear();
		for (size_t fi : vis_list) {
			for (size_t e = 0; e < 3; ++e) {
				const size_t nb = faces[fi].adj[e];
				if (is_vis[nb]) continue;

				const size_t u = faces[fi].v[e];
				const size_t v = faces[fi].v[(e + 1) % 3];

				size_t outerSlot = 3;
				for (size_t ne = 0; ne < 3; ++ne) {
					if (faces[nb].adj[ne] == fi &&
						faces[nb].v[ne] == v &&
						faces[nb].v[(ne + 1) % 3] == u) {
						outerSlot = ne;
						break;
					}
				}
				if (outerSlot == 3) {
					for (size_t ne = 0; ne < 3; ++ne) {
						if (faces[nb].adj[ne] == fi) {
							outerSlot = ne;
							break;
						}
					}
				}
				horizon.push_back({ u, v, nb, outerSlot });
			}
		}

		if (horizon.size() < 3) continue;

		//Order horizon edges into a single closed CCW cycle
		ordered.clear();
		ordered.reserve(horizon.size());
		std::vector<uint8_t> used(horizon.size(), 0);
		ordered.push_back(horizon[0]);
		used[0] = 1;

		bool validCycle = true;
		for (size_t step = 1; step < horizon.size(); ++step) {
			const size_t target_u = ordered.back().v;
			size_t found = horizon.size();
			for (size_t j = 0; j < horizon.size(); ++j) {
				if (!used[j] && horizon[j].u == target_u) {
					found = j;
					break;
				}
			}
			if (found == horizon.size()) {
				validCycle = false;
				break;
			}
			used[found] = 1;
			ordered.push_back(horizon[found]);
		}
		if (!validCycle || ordered.back().v != ordered.front().u) continue;

		//Verify all new cone faces have non-degenerate normals before committing
		const size_t m = ordered.size();
		const size_t firstNew = faces.size();
		bool         allValid = true;

		std::vector<HullFace> newFaces;
		newFaces.reserve(m);
		for (size_t i = 0; i < m; ++i) {
			const auto& he = ordered[i];
			if (he.outer_slot >= 3) {
				allValid = false;
				break;
			}
			HullFace nf = makeFace(
				he.u, he.v, pIdx,
				he.outer_face,
				firstNew + ((i + 1) % m),
				firstNew + ((i + m - 1) % m));
			if (Diligent::dot(nf.n, nf.n) <= 1e-18) {
				allValid = false;
				break;
			}
			newFaces.push_back(nf);
		}
		if (!allValid) continue;

		//Commit: retire visible faces, attach new cone faces, update outer neighbors
		for (size_t fi : vis_list) faces[fi].alive = false;
		for (size_t i = 0; i < m; ++i) {
			const auto& he = ordered[i];
			faces[he.outer_face].adj[he.outer_slot] = firstNew + i;
			faces.push_back(newFaces[i]);
		}
	}

	//Compact output mesh to only hull vertices and alive triangles
	TriangleMesh out;
	std::vector<int> vmap(n, -1);
	unsigned int next_v = 0;

	for (const HullFace& f : faces) {
		if (!f.alive) continue;
		for (size_t k = 0; k < 3; ++k) {
			const size_t vi = f.v[k];
			if (vmap[vi] < 0) {
				vmap[vi] = static_cast<int>(next_v++);
				out.vertices.push_back(static_cast<float>(pts[vi].x));
				out.vertices.push_back(static_cast<float>(pts[vi].y));
				out.vertices.push_back(static_cast<float>(pts[vi].z));
			}
			out.indices.push_back(static_cast<unsigned int>(vmap[vi]));
		}
	}

	return out;
}