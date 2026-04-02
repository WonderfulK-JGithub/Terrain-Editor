#pragma once
#include "AssetManagement/ModelAsset.h"

namespace Goose
{
	class TerrainAsset
	{
	public:
		void Init(const nlohmann::json& aJson);
		void Save(nlohmann::json& aJson);

		std::vector<float>& AccessVoxelValues();
		const std::vector<float>& GetVoxelValues() const;

		MaterialInstanceID& AccessMaterial();
		MaterialInstanceID GetMaterial() const;

		std::vector<ModelAsset::MeshData>& AccessChunks();
		const std::vector<ModelAsset::MeshData>& GetChunks() const;
		Tga::Vector3<uint32_t> GetVoxelDimensions() const;
		Tga::Vector3<uint32_t> GetChunkDimensions() const;
		uint32_t GetChunkSize() const;

		void SetChunkDimensions(Tga::Vector3<uint32_t> aNewDimensions);

		float GetVoxelsPerUnit() const;
		float GetVoxelsPerUnitInverse() const;
	private:
		std::vector<float> myVoxelValues;
		std::vector<ModelAsset::MeshData> myChunks;

		MaterialInstanceID myMaterialId{218103821};

		uint32_t myChunkSize{ 16 };
		Tga::Vector3<uint32_t> myChunkDimensions{3, 2, 3};

		float myVoxelsPerUnit{1.f};
		float myVoxelsPerUnitInverse{1.f};

		TerrainID myID{};
	};
}

