#pragma once
#include <unordered_set>

#include "Document/DocumentBase.h"
#include "Document/DocumentTools/CameraController.h"
#include "Document/DocumentTools/EditorViewport.h"
#include "Document/DocumentTools/LineGrid.h"
#include "Document/DocumentTools/TransformGizmo.h"

namespace Goose
{
	enum class TerrainDocumentPanels
	{
		Viewport,
		Properties,
		LightSettings,
		Count
	};

	enum class TerrainEditMode
	{
		Sculpt,
		Erase,
		Smooth,
		Flatten,
		Ramp,
		Sculpt3D,
		Smooth3D,
		Tunnel,
	};

	enum class PointId
	{
		Start,
		End,
		None,
	};

	class TerrainDocument final : public DocumentBase
	{
	public:
		void Init(const FilePath& aFilePath) override;
		void Update(float aDeltaTime) override;
		
		void Close() override;
		void Save() override;

		struct ChunkEditData
		{
			std::vector<float> data;
			Tga::Vector3ui chunkPosition;
		};

		void CommandUpdateChunks(const std::vector<ChunkEditData>& aChunkUpdates);

		struct ResizeEditData
		{
			std::vector<float> voxelData;
			Tga::Vector3ui chunkDimensions;
		};

		void CommandUpdateChunkDimensions(const ResizeEditData& aResizeEdit);
		void CommandUpdateTerrainMaterial(const MaterialInstanceID& aMaterialInstanceID);

	private:
		void DrawObjectsToRender();

		void SetNoiseToDefault();

		void GenerateChunks(const std::vector<Tga::Vector3<uint32_t>>& aChunks);

		void GenerateSubDocks() override;
		void GenerateAllChunks();

		float GetRelativeHeight(uint32_t aX, uint32_t aZ, uint32_t aBreakPointY);
		void SetHeight(uint32_t aX, uint32_t aZ, float aNewHeight, uint32_t aStartingPoint, uint32_t aEndPoint);

		void InputCheck();
		void PointInput();
		void SculptInput();

		void DisplayProperties();
		void DisplayGizmos();

		void MakeTerrainEditCommand();

		void GenerateRamp();
		void GenerateTunnel();

		void ClampMinAndMaxPos(Tga::Vector3<uint32_t>& aMinPos, Tga::Vector3<uint32_t>& aMaxPos) const;
		void GetRampMinMaxPos(Tga::Vector3<uint32_t>& aMinPos, Tga::Vector3<uint32_t>& aMaxPos) const;
		void GetTunnelMinMaxPos(Tga::Vector3<uint32_t>& aMinPos, Tga::Vector3<uint32_t>& aMaxPos) const;

		void AddNoiseLines(Tga::Vector3<uint32_t> aMinPos, Tga::Vector3<uint32_t> aMaxPos); // Faster, but display all points as white
		void AddNoiseLinesColored(Tga::Vector3<uint32_t> aMinPos, Tga::Vector3<uint32_t> aMaxPos);

		EditorViewport myViewport;
		CameraController myCameraController;
		LineGrid myLineGrid;

		LightSettingsID myLightId = NULL_LIGHT_SETTINGS;
		LightSettings myLightSettings;
		DrawMode myCurrentDrawMode = DrawMode::PBR;

		TerrainID myTerrainId = NULL_MODEL;
		TerrainAsset myTerrain;

		Tga::Vector3i myEditChunkDimensions;// ImGui does not support unsigned, so need this extra variable

		bool mySolidXSide = false;
		bool mySolidYSide = false;
		bool mySolidZSide = false;
		
		TerrainEditMode myCurrentEditMode = TerrainEditMode::Sculpt3D;

		float myDrawRadius       = 2.5f;
		float myFallOff          = 0.2f;
		float myDrawStrength     = 1.0f;
		int myGroundLevel        = 3;
		bool myDrawDebug = false;

		std::vector<float> myReferenceVoxelValues;
		std::unordered_set<uint32_t> myCurrentEditedChunks;
		Tga::Vector3f myPickingPos;

		uint32_t mySavedClickY{};
		float mySavedHeight{};
		float mySavedClickNoiseValue{};

		PointId myPointToAdd    = PointId::Start;
		PointId mySelectedRampPoint = PointId::None;
		TransformGizmo myTransformGizmo;
		
		Tga::Vector3f myStartPoint;
		Tga::Vector3f myEndPoint;
		float myRampWidth         = 2.f;
		float myTunnelRadius = 2.f;


		DebugUtilities::LineSet myLines;
		bool myIsSaved        = true;
		bool myLightSettingsNeedsUpdate = false;
	};
}
