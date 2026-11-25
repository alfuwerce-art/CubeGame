#include "CubeChunkActor.h"

#include "CubeGameLog.h"
#include "ProceduralMeshComponent.h"

ACubeChunkActor::ACubeChunkActor()
{
	PrimaryActorTick.bCanEverTick = false;

	ProceduralMesh = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("CubeChunkMesh"));
	RootComponent = ProceduralMesh;

	ProceduralMesh->bUseComplexAsSimpleCollision = true;
	ProceduralMesh->bUseAsyncCooking = false;
	ProceduralMesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	ProceduralMesh->SetCollisionObjectType(ECC_WorldStatic);
	ProceduralMesh->SetCollisionResponseToAllChannels(ECR_Block);
	ProceduralMesh->SetGenerateOverlapEvents(false);
	ProceduralMesh->SetCastShadow(true);
	ProceduralMesh->SetMobility(EComponentMobility::Movable);
}

void ACubeChunkActor::ApplyMesh(const FCubeChunkMeshData& Data, UMaterialInterface* OpaqueMaterial, UMaterialInterface* WaterMaterial)
{
	ChunkCoord = FIntPoint(Data.ChunkX, Data.ChunkZ);
	QuadCount = Data.NumQuads();
	VoxelHash = Data.VoxelHash;
	BuildMilliseconds = Data.BuildMilliseconds;
	OpenCaves = Data.OpenCaves;

	if (!ProceduralMesh)
	{
		return;
	}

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

	if (Data.Opaque.Positions.Num() > 0)
	{
		TArray<FLinearColor> Colors;
		Colors.Reserve(Data.Opaque.Colors.Num());
		for (const FColor& Color : Data.Opaque.Colors)
		{
			Colors.Add(FLinearColor::FromSRGBColor(Color));
		}

		ProceduralMesh->CreateMeshSection_LinearColor(0, Data.Opaque.Positions, Data.Opaque.Triangles, Data.Opaque.Normals,
			EmptyUVs, Colors, EmptyTangents, true);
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
	else
	{
		ProceduralMesh->ClearMeshSection(1);
	}
}

void ACubeChunkActor::ReleaseMesh()
{
	if (ProceduralMesh)
	{
		ProceduralMesh->ClearAllMeshSections();
	}
	QuadCount = 0;
}

int32 ACubeChunkActor::GetVertexCount() const
{
	if (!ProceduralMesh || !ProceduralMesh->GetProcMeshSection(0))
	{
		return 0;
	}
	return ProceduralMesh->GetProcMeshSection(0)->ProcVertexBuffer.Num();
}
