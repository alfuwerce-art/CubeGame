#pragma once
#include "CoreMinimal.h"

namespace SwordCut
{
inline constexpr int32 Hz = 60;
inline constexpr int32 Frames = 108;
inline constexpr double Spacing = 9.;
inline constexpr auto MeshPath = TEXT("/Game/ElfRangerMannequin/мужской_манекен.мужской_манекен");
inline constexpr auto ClipPath = TEXT("/Game/ElfRangerMannequin/Attacks/AS_Greatsword_Cut.AS_Greatsword_Cut");
inline const FRotator MeshToStage(0,-90,0);
}
