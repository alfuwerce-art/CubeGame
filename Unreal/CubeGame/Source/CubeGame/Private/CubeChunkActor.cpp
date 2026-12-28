#include "CubeChunkActor.h"

#include "CubeGameLog.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "ProceduralMeshComponent.h"
#include "DynamicMeshBuilder.h"
#include "Materials/MaterialInterface.h"
#include "PrimitiveSceneProxy.h"
#include "PrimitiveUniformShaderParametersBuilder.h"
#include "SceneInterface.h"
#include "SceneView.h"
#include "StaticMeshResources.h"

void FCubeMeadowLayers::AddTree(UCubeDetailComponent* Layer)
{
	Trees.Add(Layer);
	if (bHorizon) Layer->DistanceLayer = ECubeDistanceLayer::Birch;
}

void FCubeMeadowLayers::AddGrass(UInstancedStaticMeshComponent* Layer, int32 End)
{
	Grass.Add(Layer, End);
	if (bHorizon) Layer->SetCullDistances(0, End);
}

void FCubeMeadowLayers::SetHorizon(bool bEnabled)
{
	if (bHorizon == bEnabled) return;
	bHorizon = bEnabled;
	for (const auto& Tree : Trees)
	{
		if (auto* Layer = Tree.Get())
		{
			Layer->DistanceLayer = bEnabled ? ECubeDistanceLayer::Birch : ECubeDistanceLayer::Surface;
			Layer->MarkRenderStateDirty();
		}
	}
	for (const auto& Pair : Grass)
		if (auto* Layer = Pair.Key.Get()) Layer->SetCullDistances(0, bEnabled ? Pair.Value : 0);
}

// Workers write compact, final vertex streams. Only the render thread touches
// the GPU resources. The component and any live proxies share the CPU data.
struct FCubeTileBuffers
{
	FStaticMeshVertexBuffers Vertices;
	FDynamicMeshIndexBuffer32 Indices;
	FBox Box{ForceInit};
	int32 RenderUsers = 0;
};

TSharedPtr<FCubeTileBuffers> UCubeDetailComponent::Pack(const FCubeMeshSectionData& Mesh)
{
	const int32 N = Mesh.Positions.Num();
	if (!N || Mesh.Normals.Num() != N || Mesh.Colors.Num() != N ||
		Mesh.Triangles.IsEmpty() || Mesh.Triangles.Num() % 6) return nullptr;
	auto Out = MakeShared<FCubeTileBuffers>();
	Out->Indices.Indices.Reserve(Mesh.Triangles.Num());
	for (int32 Index : Mesh.Triangles)
	{
		if (!Mesh.Positions.IsValidIndex(Index)) return nullptr;
		Out->Indices.Indices.Add(uint32(Index));
	}
	auto& V = Out->Vertices;
	V.PositionVertexBuffer.Init(N);
	V.ColorVertexBuffer.Init(N);
	V.StaticMeshVertexBuffer.Init(N, 1);
	for (int32 I = 0; I < N; ++I)
	{
		const FVector3f Normal(Mesh.Normals[I]);
		const FVector3f Tangent(1,0,0);
		V.PositionVertexBuffer.VertexPosition(I) = FVector3f(Mesh.Positions[I]);
		V.ColorVertexBuffer.VertexColor(I) = Mesh.Colors[I];
		V.StaticMeshVertexBuffer.SetVertexTangents(I, Tangent, Normal ^ Tangent, Normal);
		V.StaticMeshVertexBuffer.SetVertexUV(I, 0, FVector2f::ZeroVector);
		Out->Box += Mesh.Positions[I];
	}
	return Out;
}

namespace
{
	class FCubeDetailProxy final : public FPrimitiveSceneProxy
	{
		TSharedPtr<FCubeTileBuffers> Tile;
		FLocalVertexFactory Factory;
		FMaterialRenderProxy* Surface;
		FMaterialRelevance Relevance;
		ECubeDistanceLayer Layer;
		FVector Anchor;
		double Scale;
	public:
		explicit FCubeDetailProxy(UCubeDetailComponent* Component)
			: FPrimitiveSceneProxy(Component), Tile(Component->Buffers),
			  Factory(GetScene().GetFeatureLevel(), "CubeDetail"),
			  Surface(Component->GetMaterial(0)->GetRenderProxy()),
			  Relevance(Component->GetMaterialRelevance(GetScene().GetShaderPlatform())),
			  Layer(Component->DistanceLayer), Anchor(Component->GetComponentLocation()),
			  Scale(Component->GetComponentScale().X)
		{
			if (Layer == ECubeDistanceLayer::Tufts) Anchor += FVector(800,800,0);
		}

		virtual SIZE_T GetTypeHash() const override
		{
			static const uint8 Key = 0;
			return reinterpret_cast<SIZE_T>(&Key);
		}
		virtual uint32 GetMemoryFootprint() const override { return sizeof(*this) + GetAllocatedSize(); }

		virtual void CreateRenderThreadResources(FRHICommandListBase& Cmd) override
		{
			auto& V = Tile->Vertices;
			if (Tile->RenderUsers++ == 0)
			{
				V.PositionVertexBuffer.InitResource(Cmd);
				V.StaticMeshVertexBuffer.InitResource(Cmd);
				V.ColorVertexBuffer.InitResource(Cmd);
				Tile->Indices.InitResource(Cmd);
			}
			FLocalVertexFactory::FDataType Layout;
			V.InitComponentVF(&Factory, 0, false, Layout);
			Factory.SetData(Cmd, Layout);
			Factory.InitResource(Cmd);
		}
		virtual void DestroyRenderThreadResources() override
		{
			Factory.ReleaseResource();
			if (--Tile->RenderUsers == 0)
			{
				Tile->Indices.ReleaseResource();
				Tile->Vertices.ColorVertexBuffer.ReleaseResource();
				Tile->Vertices.StaticMeshVertexBuffer.ReleaseResource();
				Tile->Vertices.PositionVertexBuffer.ReleaseResource();
			}
		}
		virtual FPrimitiveViewRelevance GetViewRelevance(const FSceneView* View) const override
		{
			FPrimitiveViewRelevance R;
			R.bDrawRelevance = IsShown(View);
			R.bDynamicRelevance = true;
			R.bShadowRelevance = IsShadowCast(View);
			R.bRenderInMainPass = ShouldRenderInMainPass();
			R.bRenderCustomDepth = ShouldRenderCustomDepth();
			Relevance.SetPrimitiveViewRelevance(R);
			R.bVelocityRelevance = R.bOpaque && R.bRenderInMainPass && DrawsVelocity();
			return R;
		}
		virtual void GetDynamicMeshElements(const TArray<const FSceneView*>& Views, const FSceneViewFamily& Family,
			uint32 Mask, FMeshElementCollector& Collector) const override
		{
			for (int32 I = 0; I < Views.Num(); ++I)
			{
				if (!(Mask & (1u << I))) continue;
				int32 Faces = Tile->Indices.Indices.Num()/6;
				if (Layer != ECubeDistanceLayer::Surface)
				{
					const double Distance = FVector::Dist2D(Anchor, Views[I]->ViewMatrices.GetViewOrigin());
					Faces = CubeVisibleFaces(Layer, Faces, Distance, Scale);
					if (Faces == 0) continue;
				}
				FMeshBatch& Batch = Collector.AllocateMesh();
				Batch.VertexFactory = &Factory;
				Batch.MaterialRenderProxy = Surface;
				Batch.Type = PT_TriangleList;
				Batch.DepthPriorityGroup = SDPG_World;
				Batch.ReverseCulling = IsLocalToWorldDeterminantNegative();
				auto& Draw = Batch.Elements[0];
				Draw.IndexBuffer = &Tile->Indices;
				Draw.FirstIndex = Draw.MinVertexIndex = 0;
				Draw.MaxVertexIndex = Tile->Vertices.PositionVertexBuffer.GetNumVertices() - 1;
				Draw.NumPrimitives = Faces*2;
				auto& Uniforms = Collector.AllocateOneFrameResource<FDynamicPrimitiveUniformBuffer>();
				FPrimitiveUniformShaderParametersBuilder Parameters;
				BuildUniformShaderParameters(Parameters);
				Uniforms.Set(Collector.GetRHICommandList(), Parameters);
				Draw.PrimitiveUniformBufferResource = &Uniforms.UniformBuffer;
				Collector.AddMesh(I, Batch);
			}
		}
	};
}

FPrimitiveSceneProxy* UCubeDetailComponent::CreateSceneProxy()
{
	return Buffers && GetMaterial(0) ? new FCubeDetailProxy(this) : nullptr;
}

FBoxSphereBounds UCubeDetailComponent::CalcBounds(const FTransform& LocalToWorld) const
{
	return Buffers ? FBoxSphereBounds(Buffers->Box).TransformBy(LocalToWorld) : FBoxSphereBounds(ForceInit);
}

int32 UCubeDetailComponent::VertexCount() const { return Buffers ? Buffers->Vertices.PositionVertexBuffer.GetNumVertices() : 0; }
int32 UCubeDetailComponent::FaceCount() const { return Buffers ? Buffers->Indices.Indices.Num() / 6 : 0; }

ACubeChunkActor::ACubeChunkActor()
{
	PrimaryActorTick.bCanEverTick = false;

	ProceduralMesh = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("CubeChunkMesh"));
	RootComponent = ProceduralMesh;

	ProceduralMesh->bUseComplexAsSimpleCollision = true;
	// Collision cooking of a fine chunk (thousands of triangles) runs on the async cook path in game worlds instead of
	// stalling the game thread inside CreateMeshSection.
	ProceduralMesh->bUseAsyncCooking = true;
	ProceduralMesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	ProceduralMesh->SetCollisionObjectType(ECC_WorldStatic);
	ProceduralMesh->SetCollisionResponseToAllChannels(ECR_Block);
	ProceduralMesh->SetGenerateOverlapEvents(false);
	ProceduralMesh->SetCastShadow(true);
	ProceduralMesh->SetMobility(EComponentMobility::Movable);
}

void ACubeChunkActor::ApplyMesh(const FCubeChunkMeshData& Data, UMaterialInterface* OpaqueMaterial, UMaterialInterface* WaterMaterial,
	bool bCreateCollision)
{
	ChunkCoord = FIntPoint(Data.ChunkX, Data.ChunkZ);
	Subdiv = Data.VoxelSubdiv;
	QuadCount = Data.NumQuads();
	VoxelHash = Data.VoxelHash;
	BuildMilliseconds = Data.BuildMilliseconds;
	OpenCaves = Data.OpenCaves;
	bHasCollision = bCreateCollision;

	if (!ProceduralMesh)
	{
		return;
	}

	// Complex collision cooking walks every triangle, so only chunks around the player pay for it.
	ProceduralMesh->SetCollisionEnabled(bCreateCollision ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);

	if (OpaqueMaterial && AppliedOpaqueMaterial != OpaqueMaterial)
	{
		ProceduralMesh->SetMaterial(0, OpaqueMaterial);
		AppliedOpaqueMaterial = OpaqueMaterial;
	}

	if (WaterMaterial && AppliedWaterMaterial != WaterMaterial)
	{
		ProceduralMesh->SetMaterial(1, WaterMaterial);
		AppliedWaterMaterial = WaterMaterial;
	}

	TArray<FVector2D> EmptyUVs;
	TArray<FProcMeshTangent> EmptyTangents;

	GroundSections = Data.GroundTiles.Num();
	if (GroundSections > 0)
	{
		// The visual sections are independently switchable. Only the single
		// hidden height grid is cooked, once, outside the detail swap path.
		const int32 N = Data.VoxelSubdiv * FCubeChunkMeshData::TileMeters;
		FCubeMeshSectionData Collision;
		for (int32 Index = 0; Index < GroundSections; ++Index)
		{
			const FCubeMeshSectionData& Tile = Data.GroundTiles[Index];
			const int32 Base = Collision.Positions.Num();
			Collision.Positions.Append(Tile.Positions.GetData(), (N+1)*(N+1));
			// Steps and skirts are visual. The collision surface keeps the same
			// shared diagonal and heights across every change of render detail.
			for (int32 I = 0; I < N; ++I)
			for (int32 J = 0; J < N; ++J)
			{
				const int32 A = Base + I*(N+1) + J;
				Collision.Triangles.Append({A,A+1,A+N+2, A,A+N+2,A+N+1});
			}
			if (const auto* Packed = Data.RockBuffers.Find(Index))
			{
				auto* Layer = NewObject<UCubeDetailComponent>(this);
				Layer->Buffers = *Packed;
				Layer->SetupAttachment(GetRootComponent());
				Layer->SetCollisionEnabled(ECollisionEnabled::NoCollision);
				Layer->SetGenerateOverlapEvents(false);
				Layer->SetCanEverAffectNavigation(false);
				Layer->SetMaterial(0, OpaqueMaterial);
				Layer->RegisterComponent();
				Rock.Add(Index, Layer);
				continue;
			}
			ProceduralMesh->SetMaterial(Index, OpaqueMaterial);
			ProceduralMesh->CreateMeshSection(Index, Tile.Positions, Tile.Triangles, Tile.Normals, EmptyUVs, Tile.Colors, EmptyTangents, false);
		}
		if (!Data.Water.Positions.IsEmpty())
		{
			ProceduralMesh->SetMaterial(GroundSections, WaterMaterial);
			TArray<FColor> Colors;
			for (const FColor C : Data.Water.Colors) Colors.Add(FLinearColor::FromSRGBColor(C).ToFColor(false));
			ProceduralMesh->CreateMeshSection(GroundSections, Data.Water.Positions, Data.Water.Triangles,
				Data.Water.Normals, EmptyUVs, Colors, EmptyTangents, false);
		}
		if (bCreateCollision)
		{
			ProceduralMesh->CreateMeshSection(GroundSections+1, Collision.Positions, Collision.Triangles,
				Collision.Normals, EmptyUVs, Collision.Colors, EmptyTangents, true);
			ProceduralMesh->SetMeshSectionVisible(GroundSections+1, false);
		}
		return;
	}

	if (Data.bPackedLinearColors)
	{
		// In the meadow path the worker already packed linear vertex colours.
		ProceduralMesh->CreateMeshSection(0, Data.Opaque.Positions, Data.Opaque.Triangles, Data.Opaque.Normals,
			EmptyUVs, Data.Opaque.Colors, EmptyTangents, bCreateCollision);
	}
	else if (Data.Opaque.Positions.Num() > 0)
	{
		TArray<FLinearColor> Colors;
		Colors.Reserve(Data.Opaque.Colors.Num());
		for (const FColor& Color : Data.Opaque.Colors)
		{
			Colors.Add(FLinearColor::FromSRGBColor(Color));
		}

		ProceduralMesh->CreateMeshSection_LinearColor(0, Data.Opaque.Positions, Data.Opaque.Triangles, Data.Opaque.Normals,
			EmptyUVs, Colors, EmptyTangents, bCreateCollision);
	}
	else
	{
		ProceduralMesh->ClearMeshSection(0);
	}

	if (Data.Water.Positions.Num() > 0)
	{
		TArray<FLinearColor> Colors;
		Colors.Reserve(Data.Water.Colors.Num());
		for (const FColor& Color : Data.Water.Colors)
		{
			Colors.Add(FLinearColor::FromSRGBColor(Color));
		}

		ProceduralMesh->CreateMeshSection_LinearColor(1, Data.Water.Positions, Data.Water.Triangles, Data.Water.Normals,
			EmptyUVs, Colors, EmptyTangents, false);
	}
	else if (ProceduralMesh->GetProcMeshSection(1))
	{
		ProceduralMesh->ClearMeshSection(1);
	}
}

void ACubeChunkActor::ShowDetail(int32 TileIndex, TSharedPtr<FCubeTileBuffers> Buffers, UMaterialInterface* Material)
{
	if (TileIndex < 0 || TileIndex >= GroundSections || Detail.Contains(TileIndex) || !Buffers || !Material) return;
	const double Start = FPlatformTime::Seconds();
	auto* Layer = NewObject<UCubeDetailComponent>(this);
	Layer->Buffers = MoveTemp(Buffers);
	Layer->SetupAttachment(ProceduralMesh);
	constexpr int32 Side = FCubeChunkMeshData::TilesPerEdge;
	constexpr double Size = FCubeChunkMeshData::TileMeters * 100.;
	Layer->SetRelativeLocation(FVector(TileIndex / Side * Size, TileIndex % Side * Size, 0));
	Layer->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Layer->SetCanEverAffectNavigation(false);
	Layer->SetGenerateOverlapEvents(false);
	Layer->SetMaterial(0, Material);
	const double Prepared = FPlatformTime::Seconds();
	Layer->RegisterComponent();
	const double Registered = FPlatformTime::Seconds();
	if (FParse::Param(FCommandLine::Get(), TEXT("CubeStreamProfile")))
		UE_LOG(LogCubeWorld, Log, TEXT("CUBE_PATCH frame=%llu vertices=%d prepare=%.2f register=%.2f"),
			uint64(GFrameCounter), Layer->VertexCount(), (Prepared-Start)*1000., (Registered-Prepared)*1000.);
	Detail.Add(TileIndex, Layer);
	if (auto* Base = Rock.Find(TileIndex)) (*Base)->SetVisibility(false);
	else ProceduralMesh->SetMeshSectionVisible(TileIndex, false);
	QuadCount += Layer->FaceCount();
}

void ACubeChunkActor::HideDetail(int32 TileIndex)
{
	if (auto* Layer = Detail.Find(TileIndex))
	{
		if (auto* Base = Rock.Find(TileIndex)) (*Base)->SetVisibility(true);
		else ProceduralMesh->SetMeshSectionVisible(TileIndex, true);
		QuadCount -= (*Layer)->FaceCount();
		(*Layer)->UnregisterComponent();
		(*Layer)->Buffers.Reset();
		(*Layer)->DestroyComponent();
		Detail.Remove(TileIndex);
	}
}

void ACubeChunkActor::ReleaseMesh()
{
	TArray<int32> Tiles;
	Detail.GetKeys(Tiles);
	for (int32 Tile : Tiles) HideDetail(Tile);
	for (auto& Pair : Rock)
	{
		Pair.Value->UnregisterComponent();
		Pair.Value->Buffers.Reset();
		Pair.Value->DestroyComponent();
	}
	Rock.Reset();
	if (ProceduralMesh)
	{
		ProceduralMesh->ClearAllMeshSections();
	}
	GroundSections = 0;
	bHasCollision = false;
	QuadCount = 0;
}

int32 ACubeChunkActor::GetVertexCount() const
{
	if (!ProceduralMesh)
	{
		return 0;
	}
	int32 Total = 0;
	for (int32 I = 0; I < FMath::Max(1, GroundSections); ++I)
	{
		if (const auto* Layer = Rock.Find(I)) Total += (*Layer)->VertexCount();
		else if (const auto* Section = ProceduralMesh->GetProcMeshSection(I)) Total += Section->ProcVertexBuffer.Num();
	}
	for (const auto& Pair : Detail) Total += Pair.Value->VertexCount();
	return Total;
}
