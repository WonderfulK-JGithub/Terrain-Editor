#include "pchGoose.h"
#include "TerrainAsset.h"

void Goose::TerrainAsset::Init(const nlohmann::json& aJson)
{
	myID = aJson["ID"];

	if (aJson.contains("VoxelValues"))
	{
		myVoxelValues = aJson["VoxelValues"].get<std::vector<float>>();
		myChunkSize   = aJson["ChunkSize"];

		myChunkDimensions = aJson["ChunkDimensions"].get<std::array<uint32_t, 3>>();

		myVoxelsPerUnit        = aJson["VoxelsPerUnit"];
		myVoxelsPerUnitInverse = myVoxelsPerUnit / 1.f;
	}
}

void Goose::TerrainAsset::Save(nlohmann::json& aJson)
{
	aJson["ID"]              = myID;
	aJson["VoxelValues"]     = myVoxelValues;
	aJson["ChunkSize"]       = myChunkSize;
	aJson["ChunkDimensions"] = {myChunkDimensions.x, myChunkDimensions.y, myChunkDimensions.z};
	aJson["VoxelsPerUnit"]   = myVoxelsPerUnit;
}

std::vector<float>& Goose::TerrainAsset::AccessVoxelValues()
{
	return myVoxelValues;
}

const std::vector<float>& Goose::TerrainAsset::GetVoxelValues() const
{
	return myVoxelValues;
}

Goose::MaterialInstanceID& Goose::TerrainAsset::AccessMaterial()
{
	return myMaterialId;
}

Goose::MaterialInstanceID Goose::TerrainAsset::GetMaterial() const
{
	return myMaterialId;
}

std::vector<Goose::ModelAsset::MeshData>& Goose::TerrainAsset::AccessChunks()
{
	return myChunks;
}

const std::vector<Goose::ModelAsset::MeshData>& Goose::TerrainAsset::GetChunks() const
{
	return myChunks;
}

Tga::Vector3<uint32_t> Goose::TerrainAsset::GetVoxelDimensions() const
{
	return myChunkDimensions * myChunkSize + Tga::Vector3<uint32_t>{1,1,1};
}

Tga::Vector3<uint32_t> Goose::TerrainAsset::GetChunkDimensions() const
{
	return myChunkDimensions;
}

uint32_t Goose::TerrainAsset::GetChunkSize() const
{
	return myChunkSize;
}

void Goose::TerrainAsset::SetChunkDimensions(const Tga::Vector3<uint32_t> aNewDimensions)
{
	myChunkDimensions = aNewDimensions;
}

float Goose::TerrainAsset::GetVoxelsPerUnit() const
{
	return myVoxelsPerUnit;
}

float Goose::TerrainAsset::GetVoxelsPerUnitInverse() const
{
	return myVoxelsPerUnitInverse;
}
