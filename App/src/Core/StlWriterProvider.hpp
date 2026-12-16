#pragma once
#include "pch.h"

typedef Diligent::float3 float3;

class WriterProvider : public microstl::Writer::Provider {
public:
	WriterProvider(const std::vector<float>& coords, std::vector<unsigned int>& tris) : m_vertices(coords), m_indices(tris) {}

	// Return true to write nulled out normals, return false write existing normal data
	bool nullifyNormals() override { return true; }

	// Must return the number of facets/triangles that will go into the STL file
	// Will be called once before the first getFacet() call
	size_t getFacetCount() override { return m_indices.size() / 3 * (m_indices.size() > 2); }

	// Will be called once for each facet/triangle with its corresponding zero based index
	// The arrays v1, v2, v3 and n are output parameters
	void getFacet(size_t index, float v1[3], float v2[3], float v3[3], float n[3]) override {
		const size_t index1 = m_indices[index * 3] * 3, index2 = m_indices[index * 3 + 1] * 3, index3 = m_indices[index * 3 + 2] * 3;

		v1[0] = m_vertices[index1    ];
		v1[1] = m_vertices[index1 + 1];
		v1[2] = m_vertices[index1 + 2];
		v2[0] = m_vertices[index2    ];
		v2[1] = m_vertices[index2 + 1];
		v2[2] = m_vertices[index2 + 2];
		v3[0] = m_vertices[index3    ];
		v3[1] = m_vertices[index3 + 1];
		v3[2] = m_vertices[index3 + 2];
	}

private:
	const std::vector<float>& m_vertices;
	const std::vector<unsigned>& m_indices;
};