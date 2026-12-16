#include "CubeChunkActor.h"

#include "CubeGameLog.h"
#include "ProceduralMeshComponent.h"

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

	if (Data.Opaque.Positions.Num() > 0)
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
