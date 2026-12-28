#pragma once
#include "CoreMinimal.h"

namespace SwordCut
{
inline constexpr int32 Hz = 60;
inline constexpr int32 Frames = 126;
inline constexpr double Spacing = 9.;
inline constexpr auto MeshPath = TEXT("/Game/ElfRangerMannequin/мужской_манекен.мужской_манекен");
inline constexpr auto ClipPath = TEXT("/Game/ElfRangerMannequin/Attacks/AS_Greatsword_Cut.AS_Greatsword_Cut");
inline const FRotator MeshToStage(0,-90,0);

// The rear heel comes off the floor before the trailing leg swings.
// A toe pivot is still a contact. Only evaluate drift at the loaded point.
inline double Ease(double Frame,double Start,double End)
{
    const double U=FMath::Clamp((Frame-Start)/(End-Start),0.,1.);
    return U*U*(3.-2.*U);
}

struct FStep
{
    FQuat Rotation;
    FVector Ankle, Contact;
    bool bPlanted;
};

inline FStep StepAt(int32 Frame,bool Right)
{
    const FVector Home=Right ? FVector(-5,10,5) : FVector(6,-10,5);
    const FVector Land=Right ? FVector(19,7,5) : FVector(17,-10,5);
    const double Out=Right ? Ease(Frame,40,55) : Ease(Frame,20,39);
    const double Back=Right ? Ease(Frame,75,92) : Ease(Frame,94,112);
    const double Turn=Out-Back;
    const double Heel=Right ? Ease(Frame,32,43)-Ease(Frame,43,57) : 0.;
    const double Yaw=Right ? 30.-73.*Turn : -10.-21.*Turn;
    const FQuat Q=FRotator(-32.*Heel,Yaw,0.).Quaternion();
    const FVector Toe(7,0,-5);
    const FVector Roll=FRotator(0,Yaw,0).RotateVector(Toe)-Q.RotateVector(Toe);
    const double Air=4.*(Out*(1.-Out)+Back*(1.-Back));
    const FVector Swing(0.,Right ? .45 : -1.,Right ? 5. : 5.5);
    return {Q,FMath::Lerp(Home,Land,Turn)+Roll+Swing*Air,Right ? Toe : FVector(0,0,-5),Air==0.};
}
}
