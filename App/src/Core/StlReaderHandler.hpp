#include "pch.h"
#include <cstdint>
#include <vector>
#include <memory>
#include <map>

#define COMP_PRECISION 1e-6


struct Vertex {
	float x, y, z;

	Vertex(float x, float y, float z) : x(x), y(y), z(z) {}

	const double operator*(const Vertex& arg) const {
		return x * arg.x + y * arg.y + z * arg.z;
	}

	const bool operator==(const Vertex& arg) const {
		//Cube with a side of 2 * COMP_PRECISION and center at (arg.x, arg.y, arg.z)
		return fabs(x - arg.x) < COMP_PRECISION && fabs(y - arg.y) < COMP_PRECISION && fabs(z - arg.z) < COMP_PRECISION;
		//Sphere of sqrt(COMP_PRECISION) radius with center at (arg.x, arg.y, arg.z)
		return (x - arg.x) * (x - arg.x) + (y - arg.y) * (y - arg.y) + (z - arg.z) * (z - arg.z) < COMP_PRECISION;
	}
};

struct VertexComparator {
	bool operator()(const Vertex& left, const Vertex& right) const {
		return
			//Omitted if |left.x - right.x| < COMP_PRECISION, otherwise immediatly returns true if left.x < right.x
			(left.x < right.x && fabs(left.x - right.x) >= COMP_PRECISION) ||
			//Same logic for other components
			(left.y < right.y && fabs(left.y - right.y) >= COMP_PRECISION) ||
			(left.z < right.z && fabs(left.z - right.z) >= COMP_PRECISION);
	}
};

//Best case (delta < eucPrecisionSquared or cosine unsimilarity) can be noticably faster than plain euclidian distance calculation
//Needs extensive testing on real samples
bool testSimilarity(const std::pair<Vertex, double>& left, const std::pair<Vertex, double>& right) {
	constexpr double eucPrecisionSquared = 1e-12;
	constexpr float cosPrecision = 1e-3;
	const double delta = abs(left.second - right.second);
	return
		left.first * right.first > (1 - cosPrecision) * left.second * right.second && (
			delta < eucPrecisionSquared ||
			(delta - eucPrecisionSquared) * (delta - eucPrecisionSquared) < 4 * eucPrecisionSquared * (left.second < right.second ? left.second : right.second)
		);
}


//One should keep in mind that each facet's vertices are ordered CCW when looked from "outside"
//It is important since two groups of vertices that are wound differently can signal that there are different geometry pieces inside one file
//And welding such triangles would result in geometry data loss. So we need to search for patterns like:
//v1->v2->v3
//v3->v1->v2
//v2->v3->v1

struct StlReaderHandlerLhToRh : public microstl::Reader::Handler {
	StlReaderHandlerLhToRh(bool reverseWinding = false) : reverseWinding(reverseWinding) {
		clear();
	}

	// Called when the parsing is started before any other methods
	void onBegin(bool asciiMode) override {
		clear();
		this->ascii = asciiMode;
	}

	// Called with the header bytes of a binary STL file after onBinary()
	void onBinaryHeader(const uint8_t header[80]) override {
		this->header.resize(80);
		memcpy(this->header.data(), header, 80);
	}

	// Always called when parsing a binary STL. Before onFacet() is called for the first time
	virtual void onFacetCount(uint32_t triangles) {
	
	}

	// May be called when parsing an ASCII STL file with a valid name. Will be always called before onFacet()
	void onName(const std::string& name) override {
		this->name = name;
	}

	bool forceRecalculateNormals() override { return forceNormals; }
	bool disableRecalculateNormals() override { return disableNormals; }

	// Might be called in ASCII mode when an error is detected to signal the line number of the problem
	// Do not rely on this method to be called when an error occurs, its fully optional!
	void onError(size_t lineNumber) override { errorLineNumber = lineNumber;  }

	// Can be called for non-zero attribute values of facets in binary STL files after onFacet()
	virtual void onFacetAttributes(const uint8_t attributes[2]) {}

	// Called when the parsing process finishes after all other methods
	void onEnd(microstl::Result result) override { this->result = result; }

	void clear() {
		deduplicatedVertices = std::map<Vertex, unsigned int, VertexComparator>();
		indices = std::vector<unsigned int>();
		name.clear();
		header.clear();
		ascii = false;
		errorLineNumber = 0;
		result = microstl::Result::Undefined;
	}

	// Will be called for each triangle (a.k.a facet/face) in the STL file
	virtual void onFacet(const float v1[3], const float v2[3], const float v3[3], const float n[3]) override {
		Vertex V1 = { v1[0], v1[2], v1[1] };
		Vertex V2 = { v2[0], v2[2], v2[1] };
		Vertex V3 = { v3[0], v3[2], v3[1] };

		if (reverseWinding) {
			deduplicatedVertices.insert({ V1, deduplicatedVertices.size() });
			deduplicatedVertices.insert({ V3, deduplicatedVertices.size() });
			deduplicatedVertices.insert({ V2, deduplicatedVertices.size() });
			indices.insert(indices.end(), {
				deduplicatedVertices.find(V1)->second,
				deduplicatedVertices.find(V3)->second,
				deduplicatedVertices.find(V2)->second,
			});
		} else {
			deduplicatedVertices.insert({ V1, deduplicatedVertices.size() });
			deduplicatedVertices.insert({ V2, deduplicatedVertices.size() });
			deduplicatedVertices.insert({ V3, deduplicatedVertices.size() });
			indices.insert(indices.end(), {
				deduplicatedVertices.find(V1)->second,
				deduplicatedVertices.find(V2)->second,
				deduplicatedVertices.find(V3)->second,
			});
		}
	}

	bool populate(std::vector<float>& vertexTarget, std::vector<unsigned int>& indexTarget) {
		if (result != microstl::Result::Success) return false;

		size_t i = 0;
		vertexTarget = std::vector<float>(deduplicatedVertices.size() * 3);
		for (auto it = deduplicatedVertices.begin(); it != deduplicatedVertices.end(); it++, i++) {
			vertexTarget[i * 3] = it->first.x;
			vertexTarget[i * 3 + 1] = it->first.y;
			vertexTarget[i * 3 + 2] = it->first.z;	
		}

		indexTarget = std::vector<unsigned int>(indices.size());
		memcpy(indexTarget.data(), indices.data(), indices.size() * sizeof(unsigned int));

		return true;
	}


	std::map<Vertex, unsigned int, VertexComparator> deduplicatedVertices;
	std::vector<unsigned int> indices;
	std::string name;
	std::vector<uint8_t> header;
	bool ascii;
	size_t errorLineNumber;
	microstl::Result result;

	bool forceNormals = false;
	bool disableNormals = false;
	bool reverseWinding = false;
};
