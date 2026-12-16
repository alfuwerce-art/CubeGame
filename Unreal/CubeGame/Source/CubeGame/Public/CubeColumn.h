// CubeColumn.h — one generated voxel column.
//
// Ported from CubeGame's Unity runtime (VoxelColumn in Assets/CubeGame/Features/World/VoxelColumn.cs): the column is
// stored sparsely — the generator writes the surface voxel and every cave/lake edit, while the space below the
// stored range reads as default solid ground and the space above reads as air (water up to the water level). The read
// rule is kept bit-for-bit so the generated voxel field is identical to the Unity runtime.
#pragma once

#include "CoreMinimal.h"
#include "CubeVoxel.h"

class FCubeColumn
{
public:
	FCubeColumn() = default;

	float Temperature = 0.0f;
	float Humidity = 0.0f;
	float Rare = 0.0f;

	int32 Bottom = 0;
	int32 Count = 0;

	// --- generator metadata (filled by GenerateColumnVoxels; the fine render grid reads these)
	float RockWeight = 0.0f;
	float MountainWeight = 0.0f;
	/** Native top surface word (V1): blended surface colour + surface material. */
	uint32 SurfaceWord = 0;
	/** Native band word (V0): soil/rock blend under the surface. */
	uint32 BandWord = 0;
	/** Stone tint used by the fine grid for steep faces and rock blends. */
	uint32 RockWord = 0;
	/** Material word written at the cave floor (valid when bCaveOpen). */
	uint32 CaveFloorWord = 0;
	bool bCaveOpen = false;
	float CaveTopY = 0.0f;
	float CaveBottomY = 0.0f;
	int32 CaveCoverFlags = 0;

	const TArray<uint32>& GetVoxels() const { return Voxels; }
	int32 Num() const { return Count; }

	/** Highest Y that is stored (Bottom + Count − 1). */
	int32 TopStored() const { return Bottom + Count - 1; }

	/** Read rule of the Unity runtime: below Bottom → default solid; inside → stored; above → water up to y = 0, air above. */
	uint32 Read(int32 Y) const
	{
		if (Y < Bottom)
		{
			return CubeVoxel::DefaultSolid;
		}

		const int32 Index = Y - Bottom;
		if (Index < Count)
		{
			const uint32 Voxel = Voxels[Index];
			const int32 Flags = CubeVoxel::Flags(Voxel);
			if ((Flags & 0x1F) == 0 && Y < 1 && (Flags & 0x40) == 0)
			{
				return CubeVoxel::Water;
			}
			return Voxel;
		}

		return Y <= 0 ? CubeVoxel::Water : CubeVoxel::Air;
	}

	/** Highest solid voxel Y; Bottom − 1 when nothing stored is solid. */
	int32 TopSolid() const
	{
		for (int32 Y = TopStored(); Y >= Bottom; --Y)
		{
			if (CubeVoxel::IsSolid(Read(Y)))
			{
				return Y;
			}
		}
		return Bottom - 1;
	}

	void Reset(int32 InBottom, uint32 V0, uint32 V1)
	{
		Bottom = InBottom;
		Voxels.Reset(4);
		Voxels.Add(V0);
		Voxels.Add(V1);
		Count = 2;
	}

	/** Grow down/up; explicitly placed voxels keep their 0x80 mark. */
	void SetAt(int32 Index, uint32 Value)
	{
		if (Index < 0)
		{
			const int32 Grow = -Index;
			TArray<uint32> Bigger;
			Bigger.SetNumUninitialized(Count + Grow + 4);
			FMemory::Memzero(Bigger.GetData(), Bigger.Num() * sizeof(uint32));
			FMemory::Memcpy(Bigger.GetData() + Grow, Voxels.GetData(), Count * sizeof(uint32));
			Voxels = MoveTemp(Bigger);
			Count += Grow;
			Bottom -= Grow;
			Voxels[0] = Value;
			return;
		}

		if (Index >= Count)
		{
			if (Index >= Voxels.Num())
			{
				Voxels.SetNumZeroed(FMath::Max(Index + 4, Voxels.Num() * 2));
			}
			Count = Index + 1;
		}

		const uint32 Cell = Voxels[Index];
		if ((CubeVoxel::Flags(Cell) & 0x80) != 0)
		{
			if ((CubeVoxel::Flags(Value) & 0x1F) == 0)
			{
				return;
			}
			Voxels[Index] = Value | 0x80000000u;
			return;
		}

		Voxels[Index] = Value;
	}
private:
	TArray<uint32> Voxels;
};
