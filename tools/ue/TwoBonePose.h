#pragma once
#include "CoreMinimal.h"
#include "ReferenceSkeleton.h"

// Isolated editor utility from 2cf6c90. Supply valid chain names, component-space
// parent transforms, a nonzero target direction and a non-collinear pole.
namespace CubeGame::AnimationTools
{
struct FPose
{
    const FReferenceSkeleton& Ref;
    TArray<FTransform> Bones;
    double MaxMiss = 0.;

    int32 Id(FName Name) const { return Ref.FindBoneIndex(Name); }
    FVector Offset(FName Name) const { return Ref.GetRefBonePose()[Id(Name)].GetTranslation(); }
    FVector Pos(FName Name) const { return Bones[Id(Name)].GetTranslation(); }

    void Set(FName Name, const FQuat& Rotation)
    {
        const int32 Index = Id(Name);
        Bones[Index] = FTransform(Rotation, Bones[Ref.GetParentIndex(Index)].TransformPosition(Offset(Name)));
    }

    // Fix both lengths. The pole specifies the anatomical elbow/knee plane.
    void Limb(FName Start, FName Middle, FName End, FVector Goal, FVector Pole, FQuat EndQ, FQuat Twist)
    {
        const FVector Origin = Pos(Start);
        const FVector Dir = (Goal-Origin).GetSafeNormal();
        const double A = Offset(Middle).Size(), B = Offset(End).Size();
        const double Distance = FMath::Clamp((Goal-Origin).Size(), FMath::Abs(A-B)+.01, A+B-.01);
        const double Along = (A*A - B*B + Distance*Distance)/(2*Distance);
        const FVector Bend = FVector::VectorPlaneProject(Pole, Dir).GetSafeNormal();
        const FVector Upper = Dir*Along + Bend*FMath::Sqrt(FMath::Max(0., A*A-Along*Along));
        const FVector Lower = Dir*Distance - Upper;
        auto Align = [](FVector Rest, FVector Target, FQuat Base)
        {
            return FQuat::FindBetweenNormals(Base.RotateVector(Rest.GetSafeNormal()), Target.GetSafeNormal()) * Base;
        };
        Set(Start, Align(Offset(Middle), Upper, Twist));
        Set(Middle, Align(Offset(End), Lower, EndQ));
        Set(End, EndQ);
        MaxMiss = FMath::Max(MaxMiss, FVector::Dist(Pos(End), Goal));
    }
};
}
