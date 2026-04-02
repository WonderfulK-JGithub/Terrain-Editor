#include "TerrainDocument.h"

#include "Document/DocumentSharedFunctions.h"

#include <imgui_internal.h>
#include <AssetManagement/TerrainAsset/TerrainCreation.h>
#include <Command/GenericCommands/UpdateCommand.hpp>
#include <algorithm>
#include <Rendering/RenderSystem/RenderSystem.h>

#define MULTI_THREAD

uint32_t localSizeZ{};

void Goose::TerrainDocument::Init(const FilePath& aFilePath)
{
	myViewport.Init();

	const std::string terrainFileName = aFilePath.filename().generic_string();

	myImGuiName        = Tga::StringRegistry::RegisterOrGetString(terrainFileName);
	myFilePathStringID = Tga::StringRegistry::RegisterOrGetString(aFilePath.generic_string());

	myTerrainId = GetTerrainRegistry().GetIDFromString(myImGuiName.GetString());
	myTerrain = GetTerrainRegistry().AccessAssetFromID(myTerrainId);

	myPanelNames.resize(static_cast<size_t>(TerrainDocumentPanels::Count));
	myPanelInfos.resize(static_cast<size_t>(TerrainDocumentPanels::Count));

	myPanelNames[static_cast<int>(TerrainDocumentPanels::Viewport)]   = "Viewport##Document: " + terrainFileName;
	myPanelNames[static_cast<int>(TerrainDocumentPanels::Properties)] = "Properties##Document: " + terrainFileName;
	myPanelNames[static_cast<int>(TerrainDocumentPanels::LightSettings)] = "Light Settings##Document: " + terrainFileName;

	myPanelWindowFlags = ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove;

	myCameraController.Init();

	myTerrain.AccessChunks().resize(myTerrain.GetChunkDimensions().x * myTerrain.GetChunkDimensions().y * myTerrain.GetChunkDimensions().z);

	if (myTerrain.AccessVoxelValues().empty())
	{
		const Tga::Vector3ui voxelDim = myTerrain.GetVoxelDimensions();
		myTerrain.AccessVoxelValues().resize(voxelDim.x * voxelDim.y * voxelDim.z);
		
		SetNoiseToDefault();
	}

	GenerateAllChunks();

	myReferenceVoxelValues = myTerrain.AccessVoxelValues();

	myEditChunkDimensions = Tga::Vector3i(myTerrain.GetChunkDimensions().x, myTerrain.GetChunkDimensions().y,
	                                      myTerrain.GetChunkDimensions().z);

	//TerrainCreation::GenerateMesh(myTerrain.AccessChunks().back(), myTerrain.AccessVoxelValues().data(), size);
	//TerrainCreation::GenerateMesh(myTerrain.AccessChunks().back(), myTerrain.AccessVoxelValues().data(), myTerrain.GetVoxelDimensions().x);


}

void Goose::TerrainDocument::Update(const float aDeltaTime)
{
	BaseUpdate();
	if (myWasVisibleLastFrame == false && myIsVisible)
	{
		myViewport.Resize(myViewport.GetViewportSize());
		RenderSystem::RenderContext::GlobalRenderContext.lightSettings      = myLightSettings;
		RenderSystem::RenderContext::GlobalRenderContext.applyLightSettings = true;
	}

	if (myIsVisible == false)
	{
		return;
	}

	localSizeZ = myTerrain.GetVoxelDimensions().x * myTerrain.GetVoxelDimensions().y;

	myCameraController.Update(aDeltaTime, myPanelInfos[static_cast<size_t>(TerrainDocumentPanels::Viewport)]);

	{
		myViewport.AccessCamera().SetTransform(myCameraController.AccessTransform());

		myViewport.BeginDraw();

		myViewport.SetupColorPass();

		myLineGrid.Update(myViewport.AccessCamera());
		myLineGrid.Draw();

		DrawObjectsToRender();

		myViewport.EndDraw();
	}

	if (InputHandler::IsKeyPressed(KeyCode::F6))
	{
		int newDrawMode;
		if (InputHandler::IsKeyDown(KeyCode::Shift))
		{
			newDrawMode = static_cast<int>(myCurrentDrawMode) - 1;
			if (newDrawMode < 0)
			{
				newDrawMode = 6;
			}
		}
		else
		{
			newDrawMode = static_cast<int>(myCurrentDrawMode) + 1;
			if (newDrawMode > 6)
			{
				newDrawMode = 0;
			}
		}

		myCurrentDrawMode = static_cast<DrawMode>(newDrawMode);
	}

	const bool allowViewportInput = InputHandler::IsKeyDown(KeyCode::MouseLeftButton)
		? (myPanelInfos[static_cast<size_t>(TerrainDocumentPanels::Viewport)] & PanelFlag_Focused) != 0u
		: (myPanelInfos[static_cast<size_t>(TerrainDocumentPanels::Viewport)] & PanelFlag_Hovered) != 0u;

	if (allowViewportInput)
	{
		InputCheck();
	}

	
	ImGuiWindowFlags flags = myPanelWindowFlags;
	if (myIsSaved == false)
	{
		flags |= ImGuiWindowFlags_UnsavedDocument;
	}

	ImGui::Begin(myPanelNames[static_cast<size_t>(TerrainDocumentPanels::Viewport)].c_str(), nullptr, flags);
	SetPanelInfo(myPanelInfos[static_cast<size_t>(TerrainDocumentPanels::Viewport)]);

	myViewport.DisplayRenderTarget(myCurrentDrawMode);
	DisplayGizmos();

	ImGui::End();

	ImGui::Begin(myPanelNames[static_cast<size_t>(TerrainDocumentPanels::LightSettings)].c_str(), nullptr, myPanelWindowFlags);
	SetPanelInfo(myPanelInfos[static_cast<size_t>(TerrainDocumentPanels::LightSettings)]);

	myLightSettingsNeedsUpdate = Goose::DocumentSharedFunctions::DisplayLightSettingsEdit(myLightSettings, myLightId);

	ImGui::End();

	ImGui::Begin(myPanelNames[static_cast<size_t>(TerrainDocumentPanels::Properties)].c_str(), nullptr, myPanelWindowFlags);
	SetPanelInfo(myPanelInfos[static_cast<size_t>(TerrainDocumentPanels::Properties)]);
	DisplayProperties();
	ImGui::End();

	
}

void Goose::TerrainDocument::DrawObjectsToRender()
{
	if (myLightSettingsNeedsUpdate)
	{
		myLightSettings.directionalVector.Normalize();
		RenderSystem::RenderContext::GlobalRenderContext.lightSettings = myLightSettings;
		RenderSystem::RenderContext::GlobalRenderContext.applyLightSettings = true;
		myLightSettingsNeedsUpdate = false;
	}

	for (auto& meshData : myTerrain.GetChunks())
	{
		if (meshData.NumberOfVertices == 0)
		{
			continue;
		}

		if (myDrawDebug)
		{
			RenderSystem::Debug::DrawBox(meshData.Bounds.Center, {}, meshData.Bounds.BoxExtents, { 0.f, 1.f, 0.2f, 1.f });
		}

		ModelInstanceData instance;
		RenderSystem::SubmitUnBatched(myTerrain.GetMaterial(), &meshData, instance);
		

		
	}

	if (myDrawDebug)
	{
		RenderSystem::Debug::DrawLineSet(myLines);
	}
	myLines.fromPositions.clear();
	myLines.toPositions.clear();
	myLines.colors.clear();

	/*TerrainCreation::globalCubeLimit = (uint32_t)myShowcaseTimer;
	uint32_t maxLimit = (myTerrain.GetVoxelDimensions().x - 1u) *
		(myTerrain.GetVoxelDimensions().x - 1u) *
		(myTerrain.GetVoxelDimensions().x - 1u);
	if (TerrainCreation::globalCubeLimit <= maxLimit)
	{
		uint32_t zSize2 = (myTerrain.GetVoxelDimensions().x) * (myTerrain.GetVoxelDimensions().y);

		for (uint32_t z = 0; z < myTerrain.GetVoxelDimensions().z; ++z)
		{
			for (uint32_t x = 0; x < myTerrain.GetVoxelDimensions().x; ++x)
			{
				for (uint32_t y = 0; y < myTerrain.GetVoxelDimensions().y; ++y)
				{
					float value = myTerrain.AccessVoxelValues()[z * zSize2 + x * (myTerrain.GetVoxelDimensions().y) + y];
					Tga::Color color = Tga::Color::White() * value;
					color.a = 1.f;
					RenderSystem::Debug::DrawSphere(Tga::Vector3f{ (float)x,(float)y,(float)z }, 0.03f, color);
				}
			}
		}
		uint32_t zSize = (myTerrain.GetVoxelDimensions().x - 1u) * (myTerrain.GetVoxelDimensions().y - 1u);

		uint32_t z = (TerrainCreation::globalCubeLimit - 1u) / (zSize);
		uint32_t left = (TerrainCreation::globalCubeLimit - 1u) - z * zSize;
		uint32_t x = left / (myTerrain.GetVoxelDimensions().y - 1u);
		uint32_t y = left % (myTerrain.GetVoxelDimensions().y - 1u);

		constexpr Tga::Vector3<TerrainCreation::ChunkSizeType> cornerChecks[8] = {
				Tga::Vector3<TerrainCreation::ChunkSizeType>(0, 0, 0),
				Tga::Vector3<TerrainCreation::ChunkSizeType>(1, 0, 0),
				Tga::Vector3<TerrainCreation::ChunkSizeType>(1, 1, 0),
				Tga::Vector3<TerrainCreation::ChunkSizeType>(0, 1, 0),
				Tga::Vector3<TerrainCreation::ChunkSizeType>(0, 0, 1),
				Tga::Vector3<TerrainCreation::ChunkSizeType>(1, 0, 1),
				Tga::Vector3<TerrainCreation::ChunkSizeType>(1, 1, 1),
				Tga::Vector3<TerrainCreation::ChunkSizeType>(0, 1, 1)
		};
		for (auto& corner : cornerChecks)
		{
			uint32_t totalZ = z + corner.z;
			uint32_t totalY = y + corner.y;
			uint32_t totalX = x + corner.x;
			Tga::Vector3f pos{ (float)totalX,(float)totalY,(float)totalZ };
			RenderSystem::Debug::DrawSphere(pos, 0.05f, Tga::Color::Yellow(), false);
		}
	}

	if (InputHandler::IsKeyDown(KeyCode::Space))
	{
   		myShowcaseTimer += Tga::Engine::GetInstance()->GetDeltaTime() * (5.f + myShowcaseTimer / 10.f);
		GenerateAllChunks();
	}

	if (InputHandler::IsKeyPressed(KeyCode::Enter))
	{
		myShowcaseTimer = 1.f;
		GenerateAllChunks();
	}*/
}

void Goose::TerrainDocument::Close()
{
}

void Goose::TerrainDocument::Save()
{
	nlohmann::json saveJson;
	myTerrain.Save(saveJson);
	FileFunctions::SaveFileFromJson(Tga::Settings::GameAssetRoot() / GetTerrainRegistry().GetAssetFilePath(myTerrainId), saveJson);
	GetTerrainRegistry().AccessAssetFromID(myTerrainId) = myTerrain;

	myCommandManager.SetSaveCommandCount();
}

void Goose::TerrainDocument::CommandUpdateChunks(const std::vector<ChunkEditData>& aChunkUpdates)
{
	auto& voxelValues = myTerrain.AccessVoxelValues();

	const uint32_t zVoxelSize     = myTerrain.GetVoxelDimensions().x * myTerrain.GetVoxelDimensions().y;
	const uint32_t chunkVoxelSize = myTerrain.GetChunkSize() + 1;

	std::vector<Tga::Vector3ui> chunksToGenerate;

	for (auto& edit : aChunkUpdates)
	{
		uint32_t i         = 0;
		Tga::Vector3ui voxelStart = {
			edit.chunkPosition.x * myTerrain.GetChunkSize(),
			edit.chunkPosition.y * myTerrain.GetChunkSize(),
			edit.chunkPosition.z * myTerrain.GetChunkSize()
		};
		for (uint32_t z = 0; z < chunkVoxelSize; ++z)
		{
			for (uint32_t x = 0; x < chunkVoxelSize; ++x)
			{
				for (uint32_t y = 0; y < chunkVoxelSize; ++y)
				{
					const uint32_t voxelIndex = (z + voxelStart.z) * zVoxelSize + (x + voxelStart.x) * myTerrain.
					                            GetVoxelDimensions().y + y + voxelStart.y;
					voxelValues[voxelIndex] = edit.data[i];
					i++;
				}
			}
		}
		chunksToGenerate.emplace_back(edit.chunkPosition);
	}

	GenerateChunks(chunksToGenerate);

	myReferenceVoxelValues = voxelValues;
}

void Goose::TerrainDocument::CommandUpdateChunkDimensions(const ResizeEditData& aResizeEdit)
{
	myTerrain.AccessVoxelValues() = aResizeEdit.voxelData;
	myTerrain.SetChunkDimensions(aResizeEdit.chunkDimensions);
	myTerrain.AccessChunks().resize(myTerrain.GetChunkDimensions().x * myTerrain.GetChunkDimensions().y * myTerrain.GetChunkDimensions().z);

	myEditChunkDimensions = {
		static_cast<int>(aResizeEdit.chunkDimensions.x),
		static_cast<int>(aResizeEdit.chunkDimensions.y) ,
		static_cast<int>(aResizeEdit.chunkDimensions.z)
	};
	myReferenceVoxelValues = myTerrain.AccessVoxelValues();
	GenerateAllChunks();
}

void Goose::TerrainDocument::CommandUpdateTerrainMaterial(const MaterialInstanceID& aMaterialInstanceID)
{
	myTerrain.AccessMaterial() = aMaterialInstanceID;
}

void Goose::TerrainDocument::SetNoiseToDefault()
{
	const Tga::Vector3ui voxelDim = myTerrain.GetVoxelDimensions();
	const uint32_t zSize          = voxelDim.x * voxelDim.y;
	for (uint32_t z = 0; z < voxelDim.z; ++z)
	{
		for (uint32_t x = 0; x < voxelDim.x; ++x)
		{
			for (uint32_t y = 0; y < voxelDim.y; ++y)
			{
				const float yHeight                                           = y > static_cast<uint32_t>(myGroundLevel) ? 1.f : 0.f;
				myTerrain.AccessVoxelValues()[zSize * z + voxelDim.y * x + y] = yHeight;
			}
		}
	}
}

void Goose::TerrainDocument::GenerateChunks(const std::vector<Tga::Vector3<uint32_t>>& aChunks)
{
	TerrainCreation::GenerationContext context;
	context.voxelValues = myTerrain.AccessVoxelValues().data();
	context.chunkSize = myTerrain.GetChunkSize();
	context.voxelDimensions = myTerrain.GetVoxelDimensions();
	context.unitsPerVoxel = myTerrain.GetVoxelsPerUnitInverse();

#ifdef MULTI_THREAD

	constexpr uint32_t chunksPerTask = 13;

	uint32_t currentChunkStart = 0;
	
	while (currentChunkStart + chunksPerTask < aChunks.size())
	{
		auto task = [context,currentChunkStart, this,&aChunks]()
		{
			const uint32_t zChunkSize = myTerrain.GetChunkDimensions().y * myTerrain.GetChunkDimensions().x;
			TerrainCreation::GenerationContext localContext = context;
			for (uint32_t i = currentChunkStart; i < currentChunkStart + chunksPerTask; ++i)
			{
				auto& chunk = aChunks[i];
				
				localContext.voxelStart = Tga::Vector3<uint32_t>{ chunk.x * myTerrain.GetChunkSize(), chunk.y * myTerrain.GetChunkSize(), chunk.z * myTerrain.GetChunkSize() };
				const uint32_t chunkIndex = zChunkSize * chunk.z + chunk.y * myTerrain.GetChunkDimensions().x + chunk.x;
				GenerateChunk(myTerrain.AccessChunks()[chunkIndex], localContext);
			}
		};

		ThreadPool::GetGlobalInstance().ScheduleTask(task);

		currentChunkStart += chunksPerTask;
	}

	uint32_t chunksLeft = aChunks.size() - currentChunkStart;

	if (chunksLeft > 0)
	{
		auto task = [context, currentChunkStart, chunksLeft, this, &aChunks]()
		{
			const uint32_t zChunkSize = myTerrain.GetChunkDimensions().y * myTerrain.GetChunkDimensions().x;
			TerrainCreation::GenerationContext localContext = context;
			for (uint32_t i = currentChunkStart; i < currentChunkStart + chunksLeft; ++i)
			{
				auto& chunk = aChunks[i];

				localContext.voxelStart = Tga::Vector3<uint32_t>{ chunk.x * myTerrain.GetChunkSize(), chunk.y * myTerrain.GetChunkSize(), chunk.z * myTerrain.GetChunkSize() };
				const uint32_t chunkIndex = zChunkSize * chunk.z + chunk.y * myTerrain.GetChunkDimensions().x + chunk.x;
				GenerateChunk(myTerrain.AccessChunks()[chunkIndex], localContext);
			}
		};

		ThreadPool::GetGlobalInstance().ScheduleTask(task);
	}

	ThreadPool::GetGlobalInstance().RunUntilQueEmpty();

#else

	const uint32_t zChunkSize = myTerrain.GetChunkDimensions().y * myTerrain.GetChunkDimensions().x;
	for (auto& chunk : aChunks)
	{
		context.voxelStart = Tga::Vector3<uint32_t>{ chunk.x * myTerrain.GetChunkSize(), chunk.y * myTerrain.GetChunkSize(), chunk.z * myTerrain.GetChunkSize() };
		const uint32_t chunkIndex = zChunkSize * chunk.z + chunk.y * myTerrain.GetChunkDimensions().x + chunk.x;
		GenerateChunk(myTerrain.AccessChunks()[chunkIndex], context);
	}

#endif
}

void Goose::TerrainDocument::GenerateSubDocks()
{
	const ImGuiID imGuiID     = ImGui::GetID(myImGuiName.GetString());
	const ImVec2 docSpaceSize = ImGui::GetContentRegionAvail();
	ImGui::DockSpace(imGuiID, docSpaceSize, ImGuiDockNodeFlags_None, &globalDocumentLevelWindowClass);

	const ImGuiID dockSpaceId = imGuiID;

	ImGuiID center = dockSpaceId, left = 0;

	ImGui::DockBuilderRemoveNode(dockSpaceId);
	ImGui::DockBuilderAddNode(dockSpaceId, ImGuiDockNodeFlags_DockSpace);
	ImGui::DockBuilderSetNodeSize(dockSpaceId, docSpaceSize);

	ImGui::DockBuilderSplitNode(center, ImGuiDir_Left, 0.6f, &left, &center);

	ImGui::DockBuilderDockWindow(myPanelNames[static_cast<size_t>(TerrainDocumentPanels::Viewport)].c_str(), left);
	ImGui::DockBuilderDockWindow(myPanelNames[static_cast<size_t>(TerrainDocumentPanels::Properties)].c_str(), center);
	ImGui::DockBuilderDockWindow(myPanelNames[static_cast<size_t>(TerrainDocumentPanels::LightSettings)].c_str(), center);

	ImGui::DockBuilderFinish(dockSpaceId);
}

void Goose::TerrainDocument::GenerateAllChunks()
{
	std::vector<Tga::Vector3<uint32_t>> chunksToGenerate;
	for (uint32_t chunkZ = 0; chunkZ < myTerrain.GetChunkDimensions().z; ++chunkZ)
	{
		for (uint32_t chunkY = 0; chunkY < myTerrain.GetChunkDimensions().y; ++chunkY)
		{
			for (uint32_t chunkX = 0; chunkX < myTerrain.GetChunkDimensions().x; ++chunkX)
			{
				chunksToGenerate.emplace_back(chunkX, chunkY, chunkZ);
			}
		}
	}

	GenerateChunks(chunksToGenerate);
}

float Goose::TerrainDocument::GetRelativeHeight(const uint32_t aX, const uint32_t aZ, const uint32_t aBreakPointY)
{
	auto& voxelValues = myTerrain.AccessVoxelValues();
	float lastValue{1.f};
	float height{};

	const uint32_t startIndex = aZ * localSizeZ + aX * myTerrain.GetVoxelDimensions().y;
	for (uint32_t y = 0; y < myTerrain.GetVoxelDimensions().y; ++y)
	{
		const float currentValue = voxelValues[startIndex + y];
		if (currentValue <= TerrainCreation::SURFACE_LEVEL)
		{
			lastValue = currentValue;
			height    = static_cast<float>(y);
		}
		else
		{
			if (lastValue <= TerrainCreation::SURFACE_LEVEL)
			{
				height    = (TerrainCreation::SURFACE_LEVEL - lastValue) / (currentValue - lastValue) + static_cast<float>(y) - 1.f;
				lastValue = currentValue;
			}
			if (y > aBreakPointY)
			{
				break;
			}
		}
	}

	return height;
}

void Goose::TerrainDocument::SetHeight(const uint32_t aX, const uint32_t aZ, const float aNewHeight, const uint32_t aStartingPoint,
	const uint32_t aEndPoint)
{
	auto& voxelValues = myTerrain.AccessVoxelValues();

	const uint32_t startIndex = aZ * localSizeZ + aX * myTerrain.GetVoxelDimensions().y;
	uint32_t finalY           = aEndPoint;
	for (uint32_t y = aStartingPoint; y < myTerrain.GetVoxelDimensions().y; ++y)
	{
		float& currentValue = voxelValues[startIndex + y];

		const float heightDiff = aNewHeight - static_cast<float>(y);
		if (heightDiff > 1.0f)
		{
			currentValue = 0.f;
		}
		else
		{
			if (heightDiff <= TerrainCreation::SURFACE_LEVEL)
			{
				currentValue = (TerrainCreation::SURFACE_LEVEL - heightDiff) / (1.f - heightDiff);
				//currentValue = TerrainCreation::SURFACE_LEVEL - heightDiff;
				if (y + 1 < myTerrain.GetVoxelDimensions().y)
				{
					voxelValues[startIndex + y + 1] = 1.f;
				}
			}
			else
			{
				currentValue = 0.f;
				if (y + 1 < myTerrain.GetVoxelDimensions().y)
				{
					//voxelValues[startIndex + y + 1] = 1.f - heightDiff * TerrainCreation::SURFACE_LEVEL;
					voxelValues[startIndex + y + 1] = (TerrainCreation::SURFACE_LEVEL) / heightDiff;
				}
			}
			finalY = y + 1;
			break;
		}
	}

	for (uint32_t y = finalY; y < aEndPoint && y < myTerrain.GetVoxelDimensions().y; ++y)
	{
		voxelValues[startIndex + y] = 1.f;
	}
}

void Goose::TerrainDocument::InputCheck()
{
	const Tga::Vector2i viewportPos = myViewport.GetViewportPos();
	const Tga::Vector2i mouseScreenPos         = InputHandler::GetCursorPosScreenSpace();
	const Tga::Vector2i mousePos(mouseScreenPos.x - viewportPos.x, mouseScreenPos.y - viewportPos.y);
	myPickingPos = myViewport.GetPickingPosition(mousePos);

	if (myCurrentEditMode == TerrainEditMode::Ramp || myCurrentEditMode == TerrainEditMode::Tunnel)
	{
		PointInput();
	}
	else
	{
		SculptInput();
	}

	

	if (InputHandler::IsKeyDown(KeyCode::MouseLeftButton) == false) // Can't undo while sculpting
	{
		UndoRedoInputCheck();
	}
}

void Goose::TerrainDocument::PointInput()
{
	if (InputHandler::IsKeyPressed(KeyCode::MouseLeftButton))
	{
		switch (myPointToAdd)
		{
			case PointId::Start:
			{
				myStartPoint = myPickingPos;
				myPointToAdd    = PointId::End;
			}
			break;
			case PointId::End:
			{
				myEndPoint = myPickingPos;
				myPointToAdd  = PointId::None;
			}
			break;
			default: ;
		}
	}

	if (myPointToAdd == PointId::None && InputHandler::IsKeyPressed(KeyCode::Enter))
	{
		myPointToAdd = PointId::Start;
	}
}

void Goose::TerrainDocument::SculptInput()
{
	const float deltaTime = Tga::Engine::GetInstance()->GetDeltaTime();

	const Tga::Vector3f terrainPickingPos = myPickingPos * myTerrain.GetVoxelsPerUnit();

	auto& voxelValues = myTerrain.AccessVoxelValues();

	Tga::Vector3<uint32_t> minNoisePos{
		static_cast<uint32_t>(FMath::Max(floorf(terrainPickingPos.x - myDrawRadius * myTerrain.GetVoxelsPerUnit()), 0.f)),
		static_cast<uint32_t>(FMath::Max(floorf(terrainPickingPos.y - myDrawRadius * myTerrain.GetVoxelsPerUnit()), 0.f)),
		static_cast<uint32_t>(FMath::Max(floorf(terrainPickingPos.z - myDrawRadius * myTerrain.GetVoxelsPerUnit()), 0.f))
	};
	Tga::Vector3<uint32_t> maxNoisePos{
		static_cast<uint32_t>(ceilf(terrainPickingPos.x + myDrawRadius * myTerrain.GetVoxelsPerUnit()) + 1u),
		static_cast<uint32_t>(ceilf(terrainPickingPos.y + myDrawRadius * myTerrain.GetVoxelsPerUnit()) + 1u),
		static_cast<uint32_t>(ceilf(terrainPickingPos.z + myDrawRadius * myTerrain.GetVoxelsPerUnit()) + 1u)
	};

	Tga::Vector3<uint32_t> minChunkPos = minNoisePos / myTerrain.GetChunkSize();
	Tga::Vector3<uint32_t> maxChunkPos = maxNoisePos / myTerrain.GetChunkSize();

	{
		ClampMinAndMaxPos(minNoisePos, maxNoisePos);

		maxChunkPos.x = FMath::Min(maxChunkPos.x, myTerrain.GetChunkDimensions().x - 1u);
		maxChunkPos.y = FMath::Min(maxChunkPos.y, myTerrain.GetChunkDimensions().y - 1u);
		maxChunkPos.z = FMath::Min(maxChunkPos.z, myTerrain.GetChunkDimensions().z - 1u);

		minChunkPos.x = FMath::Min(maxChunkPos.x, minChunkPos.x);
		minChunkPos.y = FMath::Min(maxChunkPos.y, minChunkPos.y);
		minChunkPos.z = FMath::Min(maxChunkPos.z, minChunkPos.z);
	}

	const uint32_t clickY = FMath::Min(static_cast<uint32_t>(roundf(terrainPickingPos.y)), myTerrain.GetVoxelDimensions().y);

	const uint32_t zSize = myTerrain.GetVoxelDimensions().x * myTerrain.GetVoxelDimensions().y;
	const uint32_t zChunkSize = myTerrain.GetChunkDimensions().y * myTerrain.GetChunkDimensions().x;

	if (InputHandler::IsKeyPressed(KeyCode::MouseLeftButton))
	{
		myCurrentEditedChunks.clear();

		mySavedClickY = clickY;
		mySavedHeight = terrainPickingPos.y;
		Tga::Vector3<uint32_t> clickedNoisePos = (minNoisePos + maxNoisePos) / 2u;
		mySavedClickNoiseValue = voxelValues[clickedNoisePos.z * zSize + clickedNoisePos.x * myTerrain.GetVoxelDimensions().y +
			clickedNoisePos.y];
	}

	if (InputHandler::IsKeyDown(KeyCode::MouseLeftButton) && myPickingPos.LengthSqr() != 0.f)
	{
		std::vector<Tga::Vector3<uint32_t>> chunksToReGenerate;

		Tga::Vector3f flatPickingPos{ terrainPickingPos.x, 0.f, terrainPickingPos.z };

		bool erase = InputHandler::IsKeyDown(KeyCode::Shift);

		const float scaledRadius = myDrawRadius * myTerrain.GetVoxelsPerUnit();

		switch (myCurrentEditMode)
		{
		case TerrainEditMode::Sculpt3D:
		{
			const float drawStrength = erase ? myDrawStrength : -myDrawStrength;
			const float radiusSquared = scaledRadius * scaledRadius;

			for (uint32_t z = minNoisePos.z; z < maxNoisePos.z; ++z)
			{
				for (uint32_t y = minNoisePos.y; y < maxNoisePos.y; ++y)
				{
					for (uint32_t x = minNoisePos.x; x < maxNoisePos.x; ++x)
					{
						const Tga::Vector3f floatPos{ static_cast<float>(x), static_cast<float>(y), static_cast<float>(z) };

						const float distanceSquared = (floatPos - terrainPickingPos).LengthSqr();
						if (distanceSquared <= radiusSquared)
						{
							const float distance = sqrtf(distanceSquared);
							const float fallOfFactor = myFallOff == 1.f ? 1.f : FMath::Clamp(FMath::InverseLerp(1.f, myFallOff, distance / scaledRadius), 0.f, 1.f);

							float& value = voxelValues[z * zSize + x * myTerrain.GetVoxelDimensions().y + y];
							value += drawStrength * deltaTime * fallOfFactor;
						}
					}
				}
			}

			for (uint32_t z = minChunkPos.z; z <= maxChunkPos.z; ++z)
			{
				for (uint32_t y = minChunkPos.y; y <= maxChunkPos.y; ++y)
				{
					for (uint32_t x = minChunkPos.x; x <= maxChunkPos.x; ++x)
					{
						const uint32_t chunkIndex = zChunkSize * z + y * myTerrain.GetChunkDimensions().x + x;
						myCurrentEditedChunks.insert(chunkIndex);
						chunksToReGenerate.emplace_back(x, y, z);
					}
				}
			}
		}
		break;
		case TerrainEditMode::Sculpt:
		{
			const float radiusSquared = scaledRadius * scaledRadius;

			for (uint32_t z = minNoisePos.z; z < maxNoisePos.z; ++z)
			{
				for (uint32_t x = minNoisePos.x; x < maxNoisePos.x; ++x)
				{
					const Tga::Vector3f floatPos{ static_cast<float>(x), 0.f, static_cast<float>(z) };
					const float distanceSquared = (floatPos - flatPickingPos).LengthSqr();
					if (distanceSquared > radiusSquared)
					{
						continue;
					}

					const float distance = sqrtf(distanceSquared);
					const float fallOfFactor = myFallOff == 1.f
						? 1.f
						: FMath::Clamp(FMath::InverseLerp(1.f, myFallOff, distance / scaledRadius), 0.f, 1.f);

					float currentHeight = GetRelativeHeight(x, z, myTerrain.GetVoxelDimensions().y);
					const float targetHeight = erase ? currentHeight - 1.f : currentHeight + 1.f;
					const float newHeight = FMath::MoveTowards(currentHeight, targetHeight, deltaTime * fallOfFactor * myDrawStrength);

					uint32_t yStart = static_cast<uint32_t>(newHeight);
					SetHeight(x, z, newHeight, yStart > 0 ? yStart - 1 : 0u, 0u);
				}

			}

			const uint32_t chunkClickY = myTerrain.GetChunkDimensions().y - 1u;
			for (uint32_t z = minChunkPos.z; z <= maxChunkPos.z; ++z)
			{
				for (uint32_t x = minChunkPos.x; x <= maxChunkPos.x; ++x)
				{
					for (uint32_t y = 0; y <= chunkClickY; ++y)
					{
						const uint32_t chunkIndex = zChunkSize * z + y * myTerrain.GetChunkDimensions().x + x;
						myCurrentEditedChunks.insert(chunkIndex);
						chunksToReGenerate.emplace_back(x, y, z);
					}
				}
			}
		}
		break;
		case TerrainEditMode::Erase:
		{
			const float radiusSquared = scaledRadius * scaledRadius;

			for (uint32_t z = minNoisePos.z; z < maxNoisePos.z; ++z)
			{
				for (uint32_t x = minNoisePos.x; x < maxNoisePos.x; ++x)
				{
					const Tga::Vector3f floatPos{ static_cast<float>(x), 0.f, static_cast<float>(z) };
					const float distanceSquared = (floatPos - flatPickingPos).LengthSqr();
					if (distanceSquared > radiusSquared)
					{
						continue;
					}

					const float distance = sqrtf(distanceSquared);
					const float fallOfFactor = myFallOff == 1.f
						? 1.f
						: FMath::Clamp(FMath::InverseLerp(1.f, myFallOff, distance / scaledRadius), 0.f, 1.f);

					float currentHeight = GetRelativeHeight(x, z, myTerrain.GetVoxelDimensions().y);
					const float targetHeight = static_cast<float>(myGroundLevel) + 0.5f;
					const float newHeight = FMath::MoveTowards(currentHeight, targetHeight, deltaTime * fallOfFactor * myDrawStrength);

					uint32_t yStart = static_cast<uint32_t>(newHeight);
					SetHeight(x, z, newHeight, yStart > 0 ? yStart - 1 : 0u, 0u);
				}
			}

			for (uint32_t z = minChunkPos.z; z <= maxChunkPos.z; ++z)
			{
				for (uint32_t x = minChunkPos.x; x <= maxChunkPos.x; ++x)
				{
					for (uint32_t y = 0; y < myTerrain.GetChunkDimensions().y; ++y)
					{
						const uint32_t chunkIndex = zChunkSize * z + y * myTerrain.GetChunkDimensions().x + x;
						myCurrentEditedChunks.insert(chunkIndex);
						chunksToReGenerate.emplace_back(x, y, z);
					}
				}
			}
		}
		break;
		case TerrainEditMode::Flatten:
		{
			const float radiusSquared = scaledRadius * scaledRadius;

			for (uint32_t z = minNoisePos.z; z < maxNoisePos.z; ++z)
			{
				for (uint32_t x = minNoisePos.x; x < maxNoisePos.x; ++x)
				{
					const Tga::Vector3f floatPos{ static_cast<float>(x), 0.f, static_cast<float>(z) };
					const float distanceSquared = (floatPos - flatPickingPos).LengthSqr();
					if (distanceSquared > radiusSquared)
					{
						continue;
					}

					const float distance = sqrtf(distanceSquared);
					const float fallOfFactor = myFallOff == 1.f
						? 1.f
						: FMath::Clamp(FMath::InverseLerp(1.f, myFallOff, distance / scaledRadius), 0.f, 1.f);
					float currentHeight = GetRelativeHeight(x, z, mySavedClickY);
					float newHeight = FMath::MoveTowards(currentHeight, mySavedHeight,
						deltaTime * fallOfFactor * myDrawStrength);

					uint32_t yStart = static_cast<uint32_t>(newHeight);
					SetHeight(x, z, newHeight, yStart > 0 ? yStart - 1 : 0u, 0u);
				}

			}

			const uint32_t chunkClickY = myTerrain.GetChunkDimensions().y - 1u;
			for (uint32_t z = minChunkPos.z; z <= maxChunkPos.z; ++z)
			{
				for (uint32_t x = minChunkPos.x; x <= maxChunkPos.x; ++x)
				{
					for (uint32_t y = 0; y <= chunkClickY; ++y)
					{
						//context.voxelStart = { x * myTerrain.GetChunkSize(), y * myTerrain.GetChunkSize(), z * myTerrain.GetChunkSize() };
						const uint32_t chunkIndex = zChunkSize * z + y * myTerrain.GetChunkDimensions().x + x;
						myCurrentEditedChunks.insert(chunkIndex);
						chunksToReGenerate.emplace_back(x, y, z);
						//GenerateChunk(myTerrain.AccessChunks()[chunkIndex], context);
					}
				}
			}
		}
		break;
		case TerrainEditMode::Smooth3D:
		{
			const float radiusSquared = scaledRadius * scaledRadius;

			constexpr uint32_t checkCount = 1;
			for (uint32_t z = minNoisePos.z; z < maxNoisePos.z; ++z)
			{
				uint32_t startCheckZ = z < checkCount ? 0 : z - checkCount;
				uint32_t endCheckZ = z >= maxNoisePos.z - checkCount ? maxNoisePos.z - 1u : z + checkCount;
				for (uint32_t y = minNoisePos.y; y < maxNoisePos.y; ++y)
				{
					uint32_t startCheckY = y < checkCount ? 0 : y - checkCount;
					uint32_t endCheckY = y >= maxNoisePos.y - checkCount ? maxNoisePos.y - 1u : y + checkCount;
					for (uint32_t x = minNoisePos.x; x < maxNoisePos.x; ++x)
					{
						const Tga::Vector3f floatPos{ static_cast<float>(x), static_cast<float>(y), static_cast<float>(z) };

						const float distanceSquared = (floatPos - terrainPickingPos).LengthSqr();
						if (distanceSquared > radiusSquared)
						{
							continue;
						}

						uint32_t startCheckX = x < checkCount ? 0 : x - checkCount;
						uint32_t endCheckX = x >= maxNoisePos.x - checkCount ? maxNoisePos.x - 1u : x + checkCount;

						float combinedValue{};
						float combinedCount{};
						bool hasGround = false;
						for (unsigned cZ = startCheckZ; cZ <= endCheckZ; ++cZ)
						{
							for (unsigned cY = startCheckY; cY <= endCheckY; ++cY)
							{
								for (unsigned cX = startCheckX; cX <= endCheckX; ++cX)
								{
									float value = voxelValues[cZ * zSize + cX * myTerrain.GetVoxelDimensions().y + cY];

									combinedValue += value;
									combinedCount += 1.f;

									if (value <= 0.5f)
									{
										hasGround = true;
									}
								}
							}
						}

						if (hasGround == false)
						{
							continue;
						}

						float& value = voxelValues[z * zSize + x * myTerrain.GetVoxelDimensions().y + y];
						float targetValue;
						targetValue = combinedValue / combinedCount;

						const float distance = sqrtf(distanceSquared);
						const float fallOfFactor = myFallOff == 1.f ? 1.f : FMath::Clamp(FMath::InverseLerp(1.f, myFallOff, distance / scaledRadius), 0.f, 1.f);

						value = FMath::MoveTowards(value, targetValue, myDrawStrength * fallOfFactor * deltaTime);
					}
				}
			}

			for (uint32_t z = minChunkPos.z; z <= maxChunkPos.z; ++z)
			{
				for (uint32_t y = minChunkPos.y; y <= maxChunkPos.y; ++y)
				{
					for (uint32_t x = minChunkPos.x; x <= maxChunkPos.x; ++x)
					{
						const uint32_t chunkIndex = zChunkSize * z + y * myTerrain.GetChunkDimensions().x + x;
						myCurrentEditedChunks.insert(chunkIndex);
						chunksToReGenerate.emplace_back(x, y, z);
					}
				}
			}
		}
		break;
		case TerrainEditMode::Smooth:
		{
			const float radiusSquared = scaledRadius * scaledRadius;

			constexpr uint32_t checkCount = 2;
			for (uint32_t z = minNoisePos.z; z < maxNoisePos.z; ++z)
			{
				uint32_t startCheckZ = z < checkCount ? 0 : z - checkCount;
				uint32_t endCheckZ = z >= maxNoisePos.z - checkCount ? maxNoisePos.z - 1u : z + checkCount;
				for (uint32_t x = minNoisePos.x; x < maxNoisePos.x; ++x)
				{
					const Tga::Vector3f floatPos{ static_cast<float>(x), 0.f, static_cast<float>(z) };

					const float distanceSquared = (floatPos - flatPickingPos).LengthSqr();
					if (distanceSquared > radiusSquared)
					{
						continue;
					}

					uint32_t startCheckX = x < checkCount ? 0 : x - checkCount;
					uint32_t endCheckX = x >= maxNoisePos.x - checkCount ? maxNoisePos.x - 1u : x + checkCount;

					float combinedHeight{};
					float combinedCount{};

					for (unsigned cZ = startCheckZ; cZ <= endCheckZ; ++cZ)
					{
						for (unsigned cX = startCheckX; cX <= endCheckX; ++cX)
						{
							float lastValue{};

							float height = 0.f;

							for (uint32_t y = 0; y < myTerrain.GetVoxelDimensions().y; ++y)
							{
								float currentValue = voxelValues[cZ * zSize + cX * myTerrain.GetVoxelDimensions().y + y];
								if (currentValue <= 0.5f)
								{
									lastValue = currentValue;
									height = static_cast<float>(y) + 0.5f - currentValue;
								}
								else
								{
									if (lastValue == 0.f)
									{
										height = static_cast<float>(y) + 0.5f - currentValue;
										lastValue = currentValue;
									}
									if (y > clickY)
									{
										break;
									}
								}
							}

							combinedHeight += height;
							combinedCount += 1.f;
						}
					}

					float yHeight = combinedHeight / combinedCount;
					uint32_t maxY = static_cast<uint32_t>(yHeight);

					const float distance = sqrtf(distanceSquared);
					const float fallOfFactor = myFallOff == 1.f
						? 1.f
						: FMath::Clamp(FMath::InverseLerp(1.f, myFallOff, distance / scaledRadius), 0.f, 1.f);
					const float delta = myDrawStrength * fallOfFactor * deltaTime;

					for (uint32_t y = 0; y < maxY; ++y)
					{
						float& value = voxelValues[z * zSize + x * myTerrain.GetVoxelDimensions().y + y];
						value = FMath::MoveTowards(value, 0.f, delta);
					}

					float heightRemainder = yHeight - floorf(yHeight);

					{
						float& value = voxelValues[z * zSize + x * myTerrain.GetVoxelDimensions().y + maxY];
						value = FMath::MoveTowards(value, (heightRemainder < 0.5f ? 0.499f - heightRemainder : 0.f), delta);
					}

					if (maxY + 1u < myTerrain.GetVoxelDimensions().y)
					{
						float& value = voxelValues[z * zSize + x * myTerrain.GetVoxelDimensions().y + maxY + 1u];
						value = FMath::MoveTowards(value, (heightRemainder > 0.5f ? 1.5f - heightRemainder : 1.f), delta);
					}

					for (uint32_t y = maxY + 2u; y < myTerrain.GetVoxelDimensions().y; ++y)
					{
						float& value = voxelValues[z * zSize + x * myTerrain.GetVoxelDimensions().y + y];
						value = FMath::MoveTowards(value, 1.f, delta);
					}
				}
			}

			for (uint32_t z = minChunkPos.z; z <= maxChunkPos.z; ++z)
			{
				for (uint32_t x = minChunkPos.x; x <= maxChunkPos.x; ++x)
				{
					for (uint32_t y = minChunkPos.y; y < myTerrain.GetChunkDimensions().y; ++y)
					{
						const uint32_t chunkIndex = zChunkSize * z + y * myTerrain.GetChunkDimensions().x + x;
						myCurrentEditedChunks.insert(chunkIndex);
						chunksToReGenerate.emplace_back(x, y, z);
					}
				}

			}
		}
		break;
		default:;
		}

		GenerateChunks(chunksToReGenerate);
	}

	if (InputHandler::IsKeyReleased(KeyCode::MouseLeftButton) && myCurrentEditedChunks.empty() == false)
	{
		MakeTerrainEditCommand();
	}
}

void Goose::TerrainDocument::DisplayProperties()
{
	auto editModeSelectable = [this](const TerrainEditMode aType, const char* aLabel, const char* aTooltip)
	{
		const bool selected = myCurrentEditMode == aType;
		if (ImGui::Selectable(aLabel, selected, 0, {20.f, 20.f}))
		{
			myCurrentEditMode = aType;
		}
		if (ImGui::IsItemHovered())
		{
			ImGui::SetTooltip("%s", aTooltip);
		}
	};

	constexpr float valueOffset = 120.f;

	if (ImGui::BeginTabBar("Properties"))
	{
		if (ImGui::BeginTabItem("Edit"))
		{
			ImGui::TextUnformatted("Height");
			editModeSelectable(TerrainEditMode::Sculpt, ICON_LC_SHOVEL, "Sculpt");
			ImGui::SameLine();
			editModeSelectable(TerrainEditMode::Erase, ICON_LC_ERASER, "Erase");
			ImGui::SameLine();
			editModeSelectable(TerrainEditMode::Smooth, ICON_LC_CIRCLE, "Smooth");
			ImGui::SameLine();
			editModeSelectable(TerrainEditMode::Flatten, ICON_LC_ARROW_DOWN_TO_LINE, "Flatten");
			ImGui::SameLine();
			editModeSelectable(TerrainEditMode::Ramp, ICON_LC_SLASH, "Ramp");

			ImGui::TextUnformatted("3D");
			editModeSelectable(TerrainEditMode::Sculpt3D, ICON_LC_BRUSH, "Sculpt 3D");
			ImGui::SameLine();
			editModeSelectable(TerrainEditMode::Smooth3D, ICON_LC_CIRCLE_ELLIPSIS, "Smooth 3D");
			ImGui::SameLine();
			editModeSelectable(TerrainEditMode::Tunnel, ICON_LC_TRAIN_FRONT_TUNNEL, "Tunnel");

			ImGui::TextUnformatted("Radius");
			ImGui::SameLine(valueOffset);
			ImGui::DragFloat("##drawRadius", &myDrawRadius, 0.05f, 0.05f, 69420.f);
			ImGui::TextUnformatted("Strength");
			ImGui::SameLine(valueOffset);
			ImGui::DragFloat("##drawStrength", &myDrawStrength, 0.05f, 0.05f, 10.f);
			ImGui::TextUnformatted("Fall Off");
			ImGui::SameLine(valueOffset);
			ImGui::DragFloat("##drawFallOff", &myFallOff, 0.05f, 0.0f, 1.f);

			ImGui::Separator();

			ImGui::TextUnformatted("Ground Level");
			ImGui::SameLine(valueOffset);
			ImGui::DragInt("##myGroundLevel", &myGroundLevel, 1.f, 0, myTerrain.GetVoxelDimensions().y);

			ImGui::TextUnformatted("Draw Debug");
			ImGui::SameLine(valueOffset);
			ImGui::Checkbox("##myDrawDebug", &myDrawDebug);

			ImGui::Separator();

			if (myCurrentEditMode == TerrainEditMode::Ramp)
			{
				ImGui::TextUnformatted("Ramp Width");
				ImGui::SameLine(valueOffset);
				ImGui::DragFloat("##rampWidth", &myRampWidth, 0.05f, 0.0f, 1000.f);

				if (myPointToAdd == PointId::None && ImGui::Button("Create Ramp"))
				{
					GenerateRamp();
				}
			}

			if (myCurrentEditMode == TerrainEditMode::Tunnel)
			{
				ImGui::TextUnformatted("Tunnel Radius");
				ImGui::SameLine(valueOffset);
				ImGui::DragFloat("##rampWidth", &myTunnelRadius, 0.05f, 0.01f, 1000.f);

				if (myPointToAdd == PointId::None && ImGui::Button("Create Tunnel"))
				{
					GenerateTunnel();
				}
			}

			ImGui::EndTabItem();
		}

		if (ImGui::BeginTabItem("Manage"))
		{
			{
				const MaterialInstanceID initialMaterial = myTerrain.AccessMaterial();
				ImGui::TextUnformatted("Number of chunks:");
				ImGui::SameLine(valueOffset);
				const uint8_t info = ImGuiUtil::DisplayMaterialReferenceEdit(myTerrain.AccessMaterial());
				if (HAS_FLAG(info, PropertyEdit::InfoFlag_EditEnded))
				{
					auto updateFunction = [](void* aTerrainDocument, UniversalInstanceID, const MaterialInstanceID& aMaterialInstanceID)
					{
						static_cast<TerrainDocument*>(aTerrainDocument)->CommandUpdateTerrainMaterial(aMaterialInstanceID);
					};

					myCommandManager.Add(std::make_shared<UpdateCommand<MaterialInstanceID>>(this, UNUSED_VALUE, initialMaterial,
					                                                                         myTerrain.GetMaterial(), updateFunction));
				}
			}

			ImGui::TextUnformatted("Number of chunks:");
			ImGui::SameLine(valueOffset);
			{
				const uint8_t info = ImGuiUtil::DisplayDragInt3("##chunkDimensions", myEditChunkDimensions.values, 0.1f, 1, 100);
				if (HAS_FLAG(info, PropertyEdit::InfoFlag_EditEnded))
				{
					const Tga::Vector3ui oldDimensions = myTerrain.GetChunkDimensions();
					const Tga::Vector3ui oldVoxelDim = myTerrain.GetVoxelDimensions();

					myTerrain.SetChunkDimensions({
													 static_cast<uint32_t>(myEditChunkDimensions.x),
													 static_cast<uint32_t>(myEditChunkDimensions.y),
													 static_cast<uint32_t>(myEditChunkDimensions.z)
						});

					const Tga::Vector3ui newVoxelDim = myTerrain.GetVoxelDimensions();
					auto& voxelValues = myTerrain.AccessVoxelValues();
					voxelValues.resize(newVoxelDim.x * newVoxelDim.y * newVoxelDim.z);
					SetNoiseToDefault();
					myTerrain.AccessChunks().resize(myTerrain.GetChunkDimensions().x * myTerrain.GetChunkDimensions().y * myTerrain.
						GetChunkDimensions().z);

					const uint32_t zOldSize = oldVoxelDim.x * oldVoxelDim.y;
					const uint32_t zNewSize = newVoxelDim.x * newVoxelDim.y;

					const Tga::Vector3ui minDimensions{
						FMath::Min(newVoxelDim.x, oldVoxelDim.x),
						FMath::Min(newVoxelDim.y, oldVoxelDim.y),
						FMath::Min(newVoxelDim.z, oldVoxelDim.z)
					};
					for (uint32_t z = 0; z < minDimensions.z; ++z)
					{
						for (uint32_t x = 0; x < minDimensions.x; ++x)
						{
							for (uint32_t y = 0; y < minDimensions.y; ++y)
							{
								voxelValues[zNewSize * z + newVoxelDim.y * x + y] = myReferenceVoxelValues[zOldSize * z + oldVoxelDim.y * x + y];
							}
						}
					}

					auto updateFunction = [](void* aTerrainDocument, UniversalInstanceID, const ResizeEditData& aResizeEdit)
						{
							static_cast<TerrainDocument*>(aTerrainDocument)->CommandUpdateChunkDimensions(aResizeEdit);
						};

					myCommandManager.Add(std::make_shared<UpdateCommand<ResizeEditData>>(this, UNUSED_VALUE,
						ResizeEditData{
							.voxelData = myReferenceVoxelValues,
							.chunkDimensions = oldDimensions
						}, ResizeEditData{
							.voxelData = voxelValues,
							.chunkDimensions = myTerrain.GetChunkDimensions()
						}, updateFunction));

					myReferenceVoxelValues = voxelValues;

					GenerateAllChunks();
				}
			}

			{
				ImGui::TextUnformatted("Solid Sides");
				uint8_t info = ImGuiUtil::DisplayBoolCheckbox("X##xSolid", &mySolidXSide);
				info |= ImGuiUtil::DisplayBoolCheckbox("Y##xSolid", &mySolidYSide);
				info |= ImGuiUtil::DisplayBoolCheckbox("Z##xSolid", &mySolidZSide);

				if ((info & PropertyEdit::InfoFlag_ChangedValue) != 0u)
				{
					// todo: do stuff here?
				}
			}
			ImGui::EndTabItem();
		}

		ImGui::EndTabBar();
	}
}

void Goose::TerrainDocument::DisplayGizmos()
{
	switch (myCurrentEditMode)
	{
		default:
			RenderSystem::Debug::DrawSphere(myPickingPos, myDrawRadius, {1.f, 1.f, 1.f, 1.f});
			RenderSystem::Debug::DrawSphere(myPickingPos, myDrawRadius * myFallOff, {0.6f, 0.6f, 0.6f, 1.f});
			break;
		case TerrainEditMode::Sculpt:
		case TerrainEditMode::Erase:
		case TerrainEditMode::Flatten:
		case TerrainEditMode::Smooth:
		{
			Tga::Matrix4x4f circleTransform = Tga::Matrix4x4f::CreateRotationAroundX(90.f);
			circleTransform.SetPosition(myPickingPos);
			RenderSystem::Debug::DrawCircleArc(circleTransform, myDrawRadius, FMath::Tau, {1.f, 1.f, 1.f, 1.f});
			RenderSystem::Debug::DrawCircleArc(circleTransform, myDrawRadius * myFallOff, FMath::Tau, {0.6f, 0.6f, 0.6f, 1.f});
			break;
		}
		case TerrainEditMode::Ramp:
		{
			if (myPointToAdd == PointId::None)
			{

				// Render noise points
				const Tga::Vector3f rampVector = myEndPoint - myStartPoint;
				const Tga::Vector3f rampDirection = rampVector.GetNormalized();
				const Tga::Vector3f rampSideDirection = rampDirection.Cross(Tga::Vector3f::Up()).GetNormalized();

				const Tga::Vector3f corners[4]{
					myStartPoint + rampSideDirection * myRampWidth,
					myEndPoint + rampSideDirection * myRampWidth,
					myEndPoint - rampSideDirection * myRampWidth,
					myStartPoint - rampSideDirection * myRampWidth
				};

				for (uint32_t i = 0; i < 4; ++i)
				{
					RenderSystem::Debug::DrawLine(corners[i], corners[(i + 1) % 4], Tga::Color::White());
				}

				Tga::Vector3ui minPos;
				Tga::Vector3ui maxPos;
				GetRampMinMaxPos(minPos, maxPos);

				AddNoiseLines(minPos, maxPos);
			}
		}
		break;
		case TerrainEditMode::Tunnel:
		{
			if (myPointToAdd == PointId::None)
			{
				// Render noise points
				const Tga::Vector3f tunnelVector = myEndPoint - myStartPoint;
				const float tunnelLength = tunnelVector.Length();
				const Tga::Vector3f tunnelDirection = tunnelVector / tunnelLength;

				RenderSystem::Debug::DrawCylinder((myStartPoint + myEndPoint) * 0.5f, tunnelDirection,myTunnelRadius,tunnelLength, Tga::Color::White());

				/*Tga::Vector3ui minPos;
				Tga::Vector3ui maxPos;
				GetTunnelMinMaxPos(minPos, maxPos);

				AddNoiseLines(minPos, maxPos);*/
			}
		}
		break;
	}

	if (myCurrentEditMode == TerrainEditMode::Ramp || myCurrentEditMode == TerrainEditMode::Tunnel)
	{
		const Tga::Camera& camera = myViewport.AccessCamera();
		const Tga::Matrix4x4f worldToProjection = camera.GetTransform().GetInverse() * camera.GetProjection();
		if (myPointToAdd == PointId::End)
		{
			ImGuiUtil::DisplayWorldSpaceHoverCircle(myStartPoint, 10.f, worldToProjection, myViewport.GetViewportPos(),
				static_cast<Tga::Vector2f>(myViewport.GetViewportSize()));

		}
		else if (myPointToAdd == PointId::None)
		{
			PointId hoveredPoint = PointId::None;
			if (mySelectedRampPoint != PointId::Start)
			{
				const bool hovered = ImGuiUtil::DisplayWorldSpaceHoverCircle(myStartPoint, 10.f, worldToProjection,
					myViewport.GetViewportPos(),
					static_cast<Tga::Vector2f>(myViewport.GetViewportSize()));
				if (hovered)
				{
					hoveredPoint = PointId::Start;
				}
			}
			if (mySelectedRampPoint != PointId::End)
			{
				const bool hovered = ImGuiUtil::DisplayWorldSpaceHoverCircle(myEndPoint, 10.f, worldToProjection,
					myViewport.GetViewportPos(),
					static_cast<Tga::Vector2f>(myViewport.GetViewportSize()));

				if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left))
				{
					mySelectedRampPoint = PointId::End;
				}
			}

			if (mySelectedRampPoint != PointId::None)
			{
				Tga::Vector3f& point = mySelectedRampPoint == PointId::Start ? myStartPoint : myEndPoint;
				Tga::Vector3f output;
				if (myTransformGizmo.DrawAndApplyTranslation(myViewport.GetCamera(), point, output, myViewport.GetViewportPos(),
					myViewport.GetViewportSize()))
				{
					point += output;
				}
			}

			const bool usingGizmo = myTransformGizmo.IsOver() && mySelectedRampPoint != PointId::None;
			if (usingGizmo == false && ImGui::IsMouseClicked(ImGuiMouseButton_Left))
			{
				mySelectedRampPoint = hoveredPoint;
			}
		}
	}
}

void Goose::TerrainDocument::MakeTerrainEditCommand()
{
	std::vector<ChunkEditData> beforeChunks;
	std::vector<ChunkEditData> afterChunks;

	auto& voxelValues             = myTerrain.AccessVoxelValues();
	const uint32_t zVoxelSize     = myTerrain.GetVoxelDimensions().x * myTerrain.GetVoxelDimensions().y;
	const uint32_t chunkVoxelSize = myTerrain.GetChunkSize() + 1;
	const uint32_t zChunkSize     = myTerrain.GetChunkDimensions().y * myTerrain.GetChunkDimensions().x;

	for (auto& editedIndex : myCurrentEditedChunks)
	{
		Tga::Vector3ui chunkPosition;
		chunkPosition.z    = editedIndex / zChunkSize;
		uint32_t remainder = editedIndex - chunkPosition.z * zChunkSize;
		chunkPosition.y    = remainder / myTerrain.GetChunkDimensions().x;
		chunkPosition.x    = remainder % myTerrain.GetChunkDimensions().x;

		ChunkEditData& before = beforeChunks.emplace_back();
		ChunkEditData& after  = afterChunks.emplace_back();

		before.data.resize(chunkVoxelSize * chunkVoxelSize * chunkVoxelSize);
		after.data.resize(chunkVoxelSize * chunkVoxelSize * chunkVoxelSize);

		uint32_t i = 0;

		Tga::Vector3ui voxelStart = chunkPosition * myTerrain.GetChunkSize();
		for (uint32_t z = 0; z < chunkVoxelSize; ++z)
		{
			for (uint32_t x = 0; x < chunkVoxelSize; ++x)
			{
				for (uint32_t y = 0; y < chunkVoxelSize; ++y)
				{
					uint32_t voxelIndex = (z + voxelStart.z) * zVoxelSize + (x + voxelStart.x) * myTerrain.GetVoxelDimensions().y + y +
					                      voxelStart.y;
					before.data[i] = myReferenceVoxelValues[voxelIndex];
					after.data[i]  = voxelValues[voxelIndex];
					i++;
				}
			}
		}

		before.chunkPosition = chunkPosition;
		after.chunkPosition  = chunkPosition;
	}

	auto updateFunction = [](void* aTerrainDocument, UniversalInstanceID, const std::vector<ChunkEditData>& aChunkEdits)
	{
		static_cast<TerrainDocument*>(aTerrainDocument)->CommandUpdateChunks(aChunkEdits);
	};

	myCommandManager.Add(std::make_shared<UpdateCommand<std::vector<ChunkEditData>>>(this, 0, beforeChunks, afterChunks, updateFunction));

	myReferenceVoxelValues = voxelValues;
}

void Goose::TerrainDocument::GenerateRamp()
{
	const Tga::Vector3f rampVector = myEndPoint - myStartPoint;
	const Tga::Vector3f rampDirection = rampVector.GetNormalized();
	const Tga::Vector3f rampSideDirection = rampDirection.Cross(Tga::Vector3f::Up()).GetNormalized();

	Tga::Vector3<uint32_t> minNoisePos;
	Tga::Vector3<uint32_t> maxNoisePos;
	GetRampMinMaxPos(minNoisePos, maxNoisePos);

	Tga::Vector3<uint32_t> minChunkPos = minNoisePos / myTerrain.GetChunkSize();
	Tga::Vector3<uint32_t> maxChunkPos = maxNoisePos / myTerrain.GetChunkSize();

	{

		maxChunkPos.x = FMath::Min(maxChunkPos.x, myTerrain.GetChunkDimensions().x - 1u);
		maxChunkPos.y = FMath::Min(maxChunkPos.y, myTerrain.GetChunkDimensions().y - 1u);
		maxChunkPos.z = FMath::Min(maxChunkPos.z, myTerrain.GetChunkDimensions().z - 1u);

		minChunkPos.x = FMath::Min(maxChunkPos.x, minChunkPos.x);
		minChunkPos.y = FMath::Min(maxChunkPos.y, minChunkPos.y);
		minChunkPos.z = FMath::Min(maxChunkPos.z, minChunkPos.z);
	}

	Tga::Vector3f flatRampDirection = rampVector;
	flatRampDirection.y = 0.f;
	const float flatRampLength = flatRampDirection.Length();
	flatRampDirection /= flatRampLength;

	auto& voxelValues = myTerrain.AccessVoxelValues();
	const uint32_t zSize = myTerrain.GetVoxelDimensions().x * myTerrain.GetVoxelDimensions().y;

	for (uint32_t z = minNoisePos.z; z < maxNoisePos.z; ++z)
	{
		for (uint32_t x = minNoisePos.x; x < maxNoisePos.x; ++x)
		{
			Tga::Vector3f flatVectorPos = Tga::Vector3f{ static_cast<float>(x), 0.f, static_cast<float>(z) } *myTerrain.
				GetVoxelsPerUnitInverse() - myStartPoint;
			flatVectorPos.y = 0.f;
			float sideDistance = flatVectorPos.Dot(rampSideDirection);
			bool outsideOfSides = FMath::Abs(sideDistance) > myRampWidth;
			// Todo: fix side scaling
			float sideDiff = FMath::Abs(sideDistance) - myRampWidth;
			if (sideDiff > myTerrain.GetVoxelsPerUnitInverse())
			{
				continue;
			}

			const float scaledSideDiff = sideDiff * myTerrain.GetVoxelsPerUnit();
			float distanceScale = 0.f;
			if (scaledSideDiff > 0.f)
			{
				distanceScale = scaledSideDiff > 0.5f ? 1.f : 0.5f + scaledSideDiff * 0.5f;
			}
			else
			{
				distanceScale = 0.f;
				if (FMath::Abs(scaledSideDiff) < 0.5f)
				{
					distanceScale = 0.5f - FMath::Abs(scaledSideDiff) * 0.5f;
				}
			}
			

			float directionDistance = flatVectorPos.Dot(flatRampDirection);
			float directionDifference = FMath::Abs(directionDistance) - flatRampLength;
			bool outsideOfLength = directionDistance > flatRampLength || directionDistance < 0.f;
			if (directionDistance > flatRampLength + myTerrain.GetVoxelsPerUnit() || directionDistance < myTerrain.GetVoxelsPerUnit() * -1.f)
			{
				continue;
			}

			const float scaledDirectionDiff = directionDifference * myTerrain.GetVoxelsPerUnit();
			if (outsideOfLength)
			{
				if (scaledDirectionDiff > 0.f)
				{
					distanceScale = scaledDirectionDiff > 0.5f ? 1.f : 0.5f + scaledDirectionDiff * 0.5f;
				}
				else
				{
					distanceScale = 0.f;
					if (FMath::Abs(scaledDirectionDiff) < 0.5f)
					{
						distanceScale = 0.5f - FMath::Abs(scaledDirectionDiff) * 0.5f;
					}
				}
			}

			float yHeight = myStartPoint.y + rampVector.y * directionDistance / flatRampLength;
			uint32_t minY = static_cast<uint32_t>(myStartPoint.y);
			uint32_t maxY = static_cast<uint32_t>(yHeight);

			//float heightRemainder = yHeight - floorf(yHeight);
			if (outsideOfSides || outsideOfLength)
			{
				for (uint32_t y = 0; y < maxY; ++y)
				{
					float& value = voxelValues[z * zSize + x * myTerrain.GetVoxelDimensions().y + y];
					if (value > distanceScale) // When adding to the sides, it should not remove nearby terrain
					{
						voxelValues[z * zSize + x * myTerrain.GetVoxelDimensions().y + y] = y <= minY ? 0.f : distanceScale;
					}
				}
			}
			else
			{
				SetHeight(x, z, yHeight, 0, static_cast<uint32_t>(yHeight));
				/*for (uint32_t y = 0; y < maxY; ++y)
				{
					voxelValues[z * zSize + x * myTerrain.GetVoxelDimensions().y + y] = 0.f;
				}

				voxelValues[z * zSize + (x)*myTerrain.GetVoxelDimensions().y + maxY] = (heightRemainder < 0.5f
					? 0.499f - heightRemainder
					: 0.f);

				if (maxY + 1u < myTerrain.GetVoxelDimensions().y)
				{
					voxelValues[z * zSize + x * myTerrain.GetVoxelDimensions().y + (maxY + 1u)] = (heightRemainder > 0.5f
						? 1.5f - heightRemainder
						: 1.f);
				}

				for (uint32_t y = maxY + 2u; y < myTerrain.GetVoxelDimensions().y; ++y)
				{
					voxelValues[z * zSize + x * myTerrain.GetVoxelDimensions().y + y] = 1.f;
				}*/
			}
		}
	}

	TerrainCreation::GenerationContext context;
	context.voxelValues = myTerrain.AccessVoxelValues().data();
	context.chunkSize = myTerrain.GetChunkSize();
	context.voxelDimensions = myTerrain.GetVoxelDimensions();
	context.unitsPerVoxel = myTerrain.GetVoxelsPerUnitInverse();

	const uint32_t zChunkSize = myTerrain.GetChunkDimensions().y * myTerrain.GetChunkDimensions().x;
	for (uint32_t z = minChunkPos.z; z <= maxChunkPos.z; ++z)
	{
		for (uint32_t x = minChunkPos.x; x <= maxChunkPos.x; ++x)
		{
			for (uint32_t y = 0; y < myTerrain.GetChunkDimensions().y; ++y)
			{
				context.voxelStart = { x * myTerrain.GetChunkSize(), y * myTerrain.GetChunkSize(), z * myTerrain.GetChunkSize() };
				const uint32_t chunkIndex = zChunkSize * z + y * myTerrain.GetChunkDimensions().x + x;
				myCurrentEditedChunks.insert(chunkIndex);

				GenerateChunk(myTerrain.AccessChunks()[chunkIndex], context);
			}
		}
	}

	MakeTerrainEditCommand();
}

void Goose::TerrainDocument::GenerateTunnel()
{
	const Tga::Vector3f tunnelVector = myEndPoint - myStartPoint;
	const float tunnelLength = tunnelVector.Length();
	const Tga::Vector3f tunnelDirection = tunnelVector / tunnelLength;

	Tga::Vector3<uint32_t> minNoisePos;
	Tga::Vector3<uint32_t> maxNoisePos;
	GetTunnelMinMaxPos(minNoisePos, maxNoisePos);

	Tga::Vector3<uint32_t> minChunkPos = minNoisePos / myTerrain.GetChunkSize();
	Tga::Vector3<uint32_t> maxChunkPos = maxNoisePos / myTerrain.GetChunkSize();

	{

		maxChunkPos.x = FMath::Min(maxChunkPos.x, myTerrain.GetChunkDimensions().x - 1u);
		maxChunkPos.y = FMath::Min(maxChunkPos.y, myTerrain.GetChunkDimensions().y - 1u);
		maxChunkPos.z = FMath::Min(maxChunkPos.z, myTerrain.GetChunkDimensions().z - 1u);

		minChunkPos.x = FMath::Min(maxChunkPos.x, minChunkPos.x);
		minChunkPos.y = FMath::Min(maxChunkPos.y, minChunkPos.y);
		minChunkPos.z = FMath::Min(maxChunkPos.z, minChunkPos.z);
	}

	auto& voxelValues = myTerrain.AccessVoxelValues();
	const uint32_t zSize = myTerrain.GetVoxelDimensions().x * myTerrain.GetVoxelDimensions().y;

	for (uint32_t z = minNoisePos.z; z < maxNoisePos.z; ++z)
	{
		for (uint32_t x = minNoisePos.x; x < maxNoisePos.x; ++x)
		{
			for (uint32_t y = minNoisePos.y; y < maxNoisePos.y; ++y)
			{
				const Tga::Vector3f floatPos{ static_cast<float>(x),static_cast<float>(y),static_cast<float>(z) };
				const Tga::Vector3f positionVector = floatPos - myStartPoint;
				const float distanceAlongDirection = positionVector.Dot(tunnelDirection);

				const Tga::Vector3f closestPointOnLine = myStartPoint + tunnelDirection * FMath::Clamp(distanceAlongDirection, 0.f, tunnelLength);
				const float distanceFromCenter = (closestPointOnLine - floatPos).Length();

				bool isOutside = distanceFromCenter > myTunnelRadius;
				if (distanceFromCenter > myTunnelRadius + myTerrain.GetVoxelsPerUnitInverse())
				{
					continue;
				}

				const float distanceDiff = fabsf(distanceFromCenter - myTunnelRadius);

				float targetValue{};

				if (isOutside)
				{
					targetValue = distanceDiff < 0.5f ? 0.5f - distanceDiff : 0.f;
				}
				else
				{
					targetValue = distanceDiff < 0.5f ? 0.5f + distanceDiff : 1.f;
				}

				/*const float distancePercent = distanceFromCenter / myTunnelRadius;
				if (myFallOff != 1.f && distancePercent > myFallOff)
				{
					targetValue = 1.f - (distancePercent - myFallOff / (1.f - myFallOff));
				}
				else
				{
					targetValue = 1.f;
				}*/

				float& value = voxelValues[z * zSize + x * myTerrain.GetVoxelDimensions().y + y];
				value = std::max(value, targetValue);
			}
		}
	}

	TerrainCreation::GenerationContext context;
	context.voxelValues = myTerrain.AccessVoxelValues().data();
	context.chunkSize = myTerrain.GetChunkSize();
	context.voxelDimensions = myTerrain.GetVoxelDimensions();
	context.unitsPerVoxel = myTerrain.GetVoxelsPerUnitInverse();

	const uint32_t zChunkSize = myTerrain.GetChunkDimensions().y * myTerrain.GetChunkDimensions().x;
	for (uint32_t z = minChunkPos.z; z <= maxChunkPos.z; ++z)
	{
		for (uint32_t x = minChunkPos.x; x <= maxChunkPos.x; ++x)
		{
			for (uint32_t y = 0; y < myTerrain.GetChunkDimensions().y; ++y)
			{
				context.voxelStart = { x * myTerrain.GetChunkSize(), y * myTerrain.GetChunkSize(), z * myTerrain.GetChunkSize() };
				const uint32_t chunkIndex = zChunkSize * z + y * myTerrain.GetChunkDimensions().x + x;
				myCurrentEditedChunks.insert(chunkIndex);

				GenerateChunk(myTerrain.AccessChunks()[chunkIndex], context);
			}
		}
	}

	MakeTerrainEditCommand();
}

void Goose::TerrainDocument::ClampMinAndMaxPos(Tga::Vector3<uint32_t>& aMinPos, Tga::Vector3<uint32_t>& aMaxPos) const
{
	const auto voxelDimensions = myTerrain.GetVoxelDimensions();

	Tga::Vector3<uint32_t> minimumPos{mySolidXSide ? 1u : 0u, mySolidYSide ? 1u : 0u, mySolidZSide ? 1u : 0u,};
	Tga::Vector3<uint32_t> maximumPos{
		mySolidXSide ? voxelDimensions.x - 1u : voxelDimensions.x,
		mySolidYSide ? voxelDimensions.y - 1u : voxelDimensions.y,
		mySolidZSide ? voxelDimensions.z - 1u : voxelDimensions.z,
	};

	aMinPos.x = FMath::Clamp(aMinPos.x, minimumPos.x, maximumPos.x);
	aMinPos.y = FMath::Clamp(aMinPos.y, minimumPos.y, maximumPos.y);
	aMinPos.z = FMath::Clamp(aMinPos.z, minimumPos.z, maximumPos.z);
	aMaxPos.x = FMath::Clamp(aMaxPos.x, minimumPos.x, maximumPos.x);
	aMaxPos.y = FMath::Clamp(aMaxPos.y, minimumPos.y, maximumPos.y);
	aMaxPos.z = FMath::Clamp(aMaxPos.z, minimumPos.z, maximumPos.z);
}

void Goose::TerrainDocument::GetRampMinMaxPos(Tga::Vector3<uint32_t>& aMinPos, Tga::Vector3<uint32_t>& aMaxPos) const
{
	const Tga::Vector3f rampVector = myEndPoint - myStartPoint;
	const Tga::Vector3f rampDirection = rampVector.GetNormalized();
	const Tga::Vector3f rampSideDirection = rampDirection.Cross(Tga::Vector3f::Up()).GetNormalized();

	const Tga::Vector3f corners[4]{
		myStartPoint + rampSideDirection * myRampWidth,
		myEndPoint + rampSideDirection * myRampWidth,
		myEndPoint - rampSideDirection * myRampWidth,
		myStartPoint - rampSideDirection * myRampWidth
	};

	Tga::Vector3f minPoint{ 69420.f };
	Tga::Vector3f maxPoint{ -69420.f };

	for (uint32_t valueIndex = 0; valueIndex < 3; ++valueIndex)
	{
		for (uint32_t cornerIndex = 0; cornerIndex < 4; ++cornerIndex)
		{
			minPoint.values[valueIndex] = FMath::Min(minPoint.values[valueIndex], corners[cornerIndex].values[valueIndex]);
			maxPoint.values[valueIndex] = FMath::Max(maxPoint.values[valueIndex], corners[cornerIndex].values[valueIndex]);
		}

		minPoint.values[valueIndex] = FMath::Max(minPoint.values[valueIndex], 0.f);
		maxPoint.values[valueIndex] = FMath::Max(maxPoint.values[valueIndex], 0.f);
	}


	aMinPos ={
		static_cast<uint32_t>(floorf(minPoint.x * myTerrain.GetVoxelsPerUnit())),
		static_cast<uint32_t>(floorf(minPoint.y * myTerrain.GetVoxelsPerUnit())),
		static_cast<uint32_t>(floorf(minPoint.z * myTerrain.GetVoxelsPerUnit()))
	};
	aMaxPos = {
		static_cast<uint32_t>(ceilf(maxPoint.x * myTerrain.GetVoxelsPerUnit()) + 1u),
		static_cast<uint32_t>(ceilf(maxPoint.y * myTerrain.GetVoxelsPerUnit()) + 1u),
		static_cast<uint32_t>(ceilf(maxPoint.z * myTerrain.GetVoxelsPerUnit()) + 1u)
	};

	ClampMinAndMaxPos(aMinPos, aMaxPos);
}

void Goose::TerrainDocument::GetTunnelMinMaxPos(Tga::Vector3<uint32_t>& aMinPos, Tga::Vector3<uint32_t>& aMaxPos) const
{
	Tga::Vector3f minPoint{ 69420.f };
	Tga::Vector3f maxPoint{ -69420.f };

	for (uint32_t valueIndex = 0; valueIndex < 3; ++valueIndex)
	{
		minPoint.values[valueIndex] = FMath::Min(minPoint.values[valueIndex], myStartPoint.values[valueIndex]);
		maxPoint.values[valueIndex] = FMath::Max(maxPoint.values[valueIndex], myStartPoint.values[valueIndex]);

		minPoint.values[valueIndex] = FMath::Min(minPoint.values[valueIndex], myEndPoint.values[valueIndex]);
		maxPoint.values[valueIndex] = FMath::Max(maxPoint.values[valueIndex], myEndPoint.values[valueIndex]);

		minPoint.values[valueIndex] = FMath::Max(minPoint.values[valueIndex], 0.f);
		maxPoint.values[valueIndex] = FMath::Max(maxPoint.values[valueIndex], 0.f);
	}


	aMinPos = {
		static_cast<uint32_t>(FMath::Max(floorf(minPoint.x - myTunnelRadius),0.f)* myTerrain.GetVoxelsPerUnit()),
		static_cast<uint32_t>(FMath::Max(floorf(minPoint.y - myTunnelRadius),0.f)* myTerrain.GetVoxelsPerUnit()),
		static_cast<uint32_t>(FMath::Max(floorf(minPoint.z - myTunnelRadius),0.f) * myTerrain.GetVoxelsPerUnit())
	};
	aMaxPos = {
		static_cast<uint32_t>(ceilf((maxPoint.x + myTunnelRadius) * myTerrain.GetVoxelsPerUnit()) + 1u),
		static_cast<uint32_t>(ceilf((maxPoint.y + myTunnelRadius) * myTerrain.GetVoxelsPerUnit()) + 1u),
		static_cast<uint32_t>(ceilf((maxPoint.z + myTunnelRadius) * myTerrain.GetVoxelsPerUnit()) + 1u)
	};

	ClampMinAndMaxPos(aMinPos, aMaxPos);
}

void Goose::TerrainDocument::AddNoiseLines(const Tga::Vector3<uint32_t> aMinPos, const Tga::Vector3<uint32_t> aMaxPos)
{
	uint32_t lineStartIndex = myLines.fromPositions.size();

	const Tga::Vector3<uint32_t> size = aMaxPos - aMinPos;
	myLines.fromPositions.resize(myLines.fromPositions.size() + size.x * size.y * size.z * 3u);
	myLines.toPositions.resize(myLines.fromPositions.size());
	myLines.colors.resize(myLines.fromPositions.size());

	for (uint32_t z = aMinPos.z; z < aMaxPos.z; ++z)
	{
		for (uint32_t y = aMinPos.y; y < aMaxPos.y; ++y)
		{
			for (uint32_t x = aMinPos.x; x < aMaxPos.x; ++x)
			{
				Tga::Vector3f floatPos = Tga::Vector3f{ static_cast<float>(x), static_cast<float>(y), static_cast<float>(z) } *myTerrain.GetVoxelsPerUnitInverse();

				constexpr float radius = 0.1f;

				constexpr Tga::Color color = Tga::Color::White();

				myLines.fromPositions[lineStartIndex] = floatPos + Tga::Vector3f{ -radius, 0.f, 0.f };
				myLines.toPositions[lineStartIndex] = floatPos + Tga::Vector3f{ radius, 0.f, 0.f };

				myLines.fromPositions[lineStartIndex + 1u] = floatPos + Tga::Vector3f{ 0.f, -radius, 0.f };
				myLines.toPositions[lineStartIndex + 1u] = floatPos + Tga::Vector3f{ 0.f, radius, 0.f };

				myLines.fromPositions[lineStartIndex + 2u] = floatPos + Tga::Vector3f{ 0.f, 0.f, -radius };
				myLines.toPositions[lineStartIndex + 2u] = floatPos + Tga::Vector3f{ 0.f, 0.f, radius };

				myLines.colors[lineStartIndex] = color;
				myLines.colors[lineStartIndex + 1u] = color;
				myLines.colors[lineStartIndex + 2u] = color;

				lineStartIndex += 3;
			}
		}
	}
}

void Goose::TerrainDocument::AddNoiseLinesColored(const Tga::Vector3<uint32_t> aMinPos, const Tga::Vector3<uint32_t> aMaxPos)
{
	const Tga::Vector3<uint32_t> size = aMaxPos - aMinPos;
	myLines.fromPositions.resize(size.x * size.y * size.z * 3u);
	myLines.toPositions.resize(myLines.fromPositions.size());
	myLines.colors.resize(myLines.fromPositions.size());

	uint32_t lineStartIndex = 0u;

	const Tga::Vector3<uint32_t> voxelDimensions = myTerrain.GetVoxelDimensions();
	const auto& voxelValues                      = myTerrain.AccessVoxelValues();

	const uint32_t zSize = voxelDimensions.x * voxelDimensions.y;
	for (uint32_t z = aMinPos.z; z < aMaxPos.z; ++z)
	{
		for (uint32_t y = aMinPos.y; y < aMaxPos.y; ++y)
		{
			for (uint32_t x = aMinPos.x; x < aMaxPos.x; ++x)
			{
				const uint32_t voxelIndex = (z * zSize + x * voxelDimensions.y + y);
				const float value = voxelValues[voxelIndex];
				Tga::Vector3f floatPos = Tga::Vector3f{ static_cast<float>(x), static_cast<float>(y), static_cast<float>(z) } * myTerrain.GetVoxelsPerUnitInverse();

				constexpr float radius = 0.1f;

				const Tga::Color color = FMath::Lerp(Tga::Color::Black(), Tga::Color::White(), value);

				myLines.fromPositions[lineStartIndex] = floatPos + Tga::Vector3f{-radius, 0.f, 0.f};
				myLines.toPositions[lineStartIndex] = floatPos + Tga::Vector3f{ radius, 0.f, 0.f };

				myLines.fromPositions[lineStartIndex + 1u] = floatPos + Tga::Vector3f{ 0.f, -radius, 0.f };
				myLines.toPositions[lineStartIndex + 1u] = floatPos + Tga::Vector3f{ 0.f, radius, 0.f };

				myLines.fromPositions[lineStartIndex + 2u] = floatPos + Tga::Vector3f{ 0.f, 0.f, -radius };
				myLines.toPositions[lineStartIndex + 2u] = floatPos + Tga::Vector3f{ 0.f, 0.f, radius };

				myLines.colors[lineStartIndex] = color;
				myLines.colors[lineStartIndex + 1u] = color;
				myLines.colors[lineStartIndex + 2u] = color;

				lineStartIndex += 3;
			}
		}
	}
}
