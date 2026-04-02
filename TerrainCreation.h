#pragma once
#include "AssetManagement/ModelAsset.h"



namespace TerrainCreation
{
	using ChunkSizeType = int16_t;

	struct GenerationContext
	{
		ChunkSizeType chunkSize = 16u;
		float unitsPerVoxel     = 1.f;
		Tga::Vector3<uint32_t> voxelDimensions;
		Tga::Vector3<uint32_t> voxelStart;
		const float* voxelValues = nullptr;

		float angleG{ FMath::Pi_Half * 0.5f };
		float angleB{ FMath::Pi_Half * 1.2f };
	};

	constexpr float SURFACE_LEVEL = 0.5f;

	void GenerateChunk(Goose::ModelAsset::MeshData& aChunkMeshData, GenerationContext aContext);
}
