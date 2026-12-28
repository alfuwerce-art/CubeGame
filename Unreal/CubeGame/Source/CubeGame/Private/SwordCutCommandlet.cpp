#include "SwordCutCommandlet.h"

#if WITH_EDITOR
#include "SwordCut.h"
#include "Engine/SkeletalMesh.h"
#include "Tools/ControlRigPose.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimData/IAnimationDataController.h"
#include "UObject/SavePackage.h"

namespace SwordCut
{
// Original blocking in the stage frame (+X forward, +Y right). Times are at 60 Hz.
// Hip leads thorax. The hand path changes direction before the tip on both rebounds.
struct FBeat
{
    int32 Frame;
    FVector Hip;
    double HipYaw, ChestYaw, Lean, Bank, Lift;
    FVector Hilt; // midpoint of the two grips, before reach constraints
    double Arc, Plane, Sweep;
};

static const FBeat Beats[] =
{
//       pelvis        twist       flex/tilt  shrug   hilt         blade angles
    {  0, { 0, 0,23},  12,  14,   5,  0,  0, {20,  6,43},  68, 11,   0},
    {  7, {-.4,1,22.4},16,  15,   7,  1, -1, {21,  6,42},  64, 10,   0},
    { 17, {-3, 3,21},  31,  34,   9,  5,  2, {18, 13,48},  70, 19,   3},
    { 26, {-4, 4,21.8},38,  56,   3,  8,  9, {12, 19,59},  95, 29,   0},
    { 32, {-3, 4,20},  29,  59,   1,  9, 13, {10, 20,62}, 121, 34,  -1},
    { 36, { 0, 2,21.5},11,  45,   4,  8, 12, {15, 19,62}, 127, 33,  -2},
    { 39, { 3, 0,22.8},-6,  23,  10,  5,  9, {23, 13,59}, 101, 35,  -3},
    { 42, { 5,-2,21.6},-19, -4,  19, -1,  5, {30,  5,51},  52, 39,  -3},
    { 45, { 6,-3,19.5},-26,-28,  27, -6,  1, {30, -5,39},   2, 45,  -6},
    { 49, { 5,-4,18.3},-29,-47,  31,-10, -3, {23,-14,32}, -29, 55, -22},
    { 54, { 4,-4,18.7},-28,-57,  29,-11, -4, {13,-21,31}, -38, 62, -47},
    { 60, { 3,-3,19.6},-22,-54,  24, -9, -3, {10,-22,33}, -30, 60, -65},
    { 68, { 1,-2,21.2},-10,-39,  16, -6, -2, {14,-18,35}, -20, 45, -54},
    { 78, {-1, 0,22.8},  6,-13,   8, -2,  0, {20, -8,38},  -5, 19, -28},
    { 90, { 0, 1,23.5}, 15, 16,   4,  1,  1, {22,  5,44},  47,  8,  -2},
    { 99, { 0, 0,23.2}, 12, 15,   5,  0,  0, {20,  6,43},  72, 10,   1},
    {108, { 0, 0,23},   12, 14,   5,  0,  0, {20,  6,43},  68, 11,   0}
};

// Preserve authored reversals and unequal spacing without overshooting extrema.
static FBeat Sample(int32 Frame)
{
    int32 I=0;
    while (Frame>Beats[I+1].Frame) ++I;
    const auto& A=Beats[I];
    const auto& B=Beats[I+1];
    const auto& Prev=Beats[FMath::Max(I-1,0)];
    const auto& Next=Beats[FMath::Min(I+2,int32(UE_ARRAY_COUNT(Beats))-1)];
    const double Span=B.Frame-A.Frame, U=(Frame-A.Frame)/Span;
    auto Curve=[&](auto Value)
    {
        const double V=(Value(B)-Value(A))/Span;
        auto Slope=[&](const FBeat& L,const FBeat& R)
        {
            if (L.Frame==R.Frame) return 0.;
            const double W=(Value(R)-Value(L))/(R.Frame-L.Frame);
            return V*W>0. ? 2.*V*W/(V+W) : 0.;
        };
        return FMath::CubicInterp(Value(A),Span*Slope(Prev,A),Value(B),Span*Slope(B,Next),U);
    };
    auto Scalar=[&](double FBeat::*Field){ return Curve([&](auto& K){ return K.*Field; }); };
    auto Point=[&](FVector FBeat::*Field)
    {
        FVector P;
        for (int32 J=0; J<3; ++J) P[J]=Curve([&](auto& K){ return (K.*Field)[J]; });
        return P;
    };
    return {Frame,Point(&FBeat::Hip),Scalar(&FBeat::HipYaw),Scalar(&FBeat::ChestYaw),
        Scalar(&FBeat::Lean),Scalar(&FBeat::Bank),Scalar(&FBeat::Lift),Point(&FBeat::Hilt),
        Scalar(&FBeat::Arc),Scalar(&FBeat::Plane),Scalar(&FBeat::Sweep)};
}

struct FSide
{
    double Sign;
    FName Thigh, Calf, Foot, Clavicle, Arm, Forearm, Hand, Grip;
};
static const FSide Sides[] = {
    {-1,"Thigh_L","Calf_L","Foot_L","Clavicle_L","UpperArm_L","Forearm_L","Hand_L","Grip_L"},
    { 1,"Thigh_R","Calf_R","Foot_R","Clavicle_R","UpperArm_R","Forearm_R","Hand_R","Grip_R"}
};

struct FSolver
{
    explicit FSolver(const FReferenceSkeleton& InRef) : Ref(InRef) {}
    const FReferenceSkeleton& Ref;
    const FQuat Base = MeshToStage.Quaternion();
    TArray<FTransform> Rest, Pose;
    TMap<int32,FQuat> Fingers;
    double MaxMiss = 0, MinTip = 999, PeakSpeed = 0, MaxDelta = 0;
    FVector LastTip;
    FString PeakBone;
    int32 Id(FName Bone) const { return Ref.FindBoneIndex(Bone); }
    FVector Pos(FName Bone) const { return Pose[Id(Bone)].GetLocation(); }
    FVector Offset(FName Bone) const { return Ref.GetRefBonePose()[Id(Bone)].GetLocation(); }

    bool Init()
    {
        if (Ref.GetNum()!=54 || Ref.GetBoneName(0)!="Root") return false;
        for (auto Name : { "Pelvis","Spine","Chest","Neck","Head" })
            if (Id(Name)<0) return false;
        for (const FSide& Side : Sides)
            for (auto Name : {Side.Thigh,Side.Calf,Side.Foot,Side.Clavicle,Side.Arm,Side.Forearm,Side.Hand,Side.Grip})
                if (Id(Name)<0) return false;
        for (int32 I=0; I<Ref.GetNum(); ++I)
        {
            const FTransform Local=Ref.GetRefBonePose()[I];
            if (!Local.GetRotation().IsIdentity(.0001) || !Local.GetScale3D().Equals(FVector::OneVector,.0001)) return false;
            Rest.Add(Local*(I ? Rest[Ref.GetParentIndex(I)] : FTransform(Base)));
        }
        // FK control offsets coincide with the rest joints on this version of the rig.
        for (FString Side : {FString("L"),FString("R")})
        {
            const FString Name=TEXT("POSE_ElfRangerMannequin_Grip_")+Side;
            auto* Asset=LoadObject<UControlRigPoseAsset>(nullptr,*(TEXT("/Game/ElfRangerMannequin/Rig/")+Name+TEXT(".")+Name));
            if (!Asset) return false;
            for (const auto& Control : Asset->Pose.GetPoses())
            {
                FString Bone=Control.Name.ToString();
                if (!Bone.RemoveFromStart(TEXT("FK_"))) return false;
                int32 I=Id(*Bone);
                if (I<0 || !Control.OffsetTransform.GetLocation().Equals(Ref.GetRefBonePose()[I].GetLocation(),.6)) return false;
                Fingers.Add(I,Control.LocalTransform.GetRotation());
            }
        }
        return Fingers.Num()==30;
    }

    void Rotate(FName Bone,FQuat Q)
    {
        const int32 I=Id(Bone);
        Pose[I]=FTransform(Q*Base,Pose[Ref.GetParentIndex(I)].TransformPosition(Offset(Bone)));
    }

    void Limb(FName Start,FName Mid,FName End,FVector Goal,FVector Pole,FQuat EndRot,double ArmSide=0)
    {
        const FVector Origin=Pos(Start);
        const FVector Dir=(Goal-Origin).GetSafeNormal();
        const double A=Offset(Mid).Size(), B=Offset(End).Size();
        const double Distance=FMath::Clamp((Goal-Origin).Size(),FMath::Abs(A-B)+.02,A+B-.02);
        const double Along=(A*A-B*B+Distance*Distance)/(2*Distance);
        const FVector Bend=FVector::VectorPlaneProject(Pole,Dir).GetSafeNormal();
        const FVector Upper=Dir*Along+Bend*FMath::Sqrt(FMath::Max(0.,A*A-Along*Along));
        const FVector Lower=Distance*Dir-Upper;
        if (ArmSide)
        {
            const FVector Normal=(Dir^Bend)*ArmSide;
            Rotate(Start,FRotationMatrix::MakeFromYZ(Upper*ArmSide,Normal).ToQuat());
            Rotate(Mid,FRotationMatrix::MakeFromYZ(Lower*ArmSide,Normal).ToQuat());
        }
        else
        {
            auto Align=[&](FName Child, FVector Aim)
            {
                const FVector Bind=EndRot.RotateVector(Base.RotateVector(Offset(Child)));
                return FQuat::FindBetweenNormals(Bind.GetSafeNormal(),Aim.GetSafeNormal())*EndRot;
            };
            Rotate(Start,Align(Mid,Upper));
            Rotate(Mid,Align(End,Lower));
        }
        Rotate(End,EndRot);
        MaxMiss=FMath::Max(MaxMiss,(Goal-Pos(End)).Size());
    }

    void Solve(int32 Frame,TArray<FTransform>& Local)
    {
        Pose=Rest;
        const FBeat K=Sample(Frame);
        const FQuat Pelvis=FRotator(-K.Lean*.27,K.HipYaw,-K.Bank*.18).Quaternion();
        const FQuat Thorax=FRotator(-K.Lean,K.ChestYaw,-K.Bank).Quaternion();
        FVector Hip=K.Hip;
        FVector Ankles[2]={{6,-10,5},{-5,10,5}};
        // Both soles are locked. Lower the centre before allowing a knee to straighten.
        for (int32 J=0; J<2; ++J)
        {
            const auto& S=Sides[J];
            const FVector D=Pelvis.RotateVector(Base.RotateVector(Offset(S.Thigh)));
            const double Reach=Offset(S.Calf).Size()+Offset(S.Foot).Size()-.5;
            const double Rise=FMath::Sqrt(FMath::Max(0.,Reach*Reach-(Hip+D-Ankles[J]).SizeSquared2D()));
            Hip.Z=FMath::Min(Hip.Z,Ankles[J].Z+Rise-D.Z);
        }
        Pose[Id("Pelvis")]=FTransform(Pelvis*Base,Hip);
        Rotate("Spine",FQuat::Slerp(Pelvis,Thorax,.62));
        Rotate("Chest",Thorax);
        const FQuat Look=FRotator(-K.Lean*.36,K.ChestYaw*.23,-K.Bank*.29).Quaternion();
        Rotate("Neck",FQuat::Slerp(Thorax,Look,.62));
        Rotate("Head",Look);
        for (int32 J=0; J<2; ++J)
        {
            const auto& S=Sides[J];
            Rotate(S.Thigh,Pelvis);
            const FQuat Foot=FRotator(0,J ? 30. : -10.,0).Quaternion();
            Limb(S.Thigh,S.Calf,S.Foot,Ankles[J],{1,.63*S.Sign,0},Foot);
            Rotate(S.Clavicle,Thorax*FRotator(0.,-S.Sign*(13.+FMath::Abs(K.ChestYaw)*.14),-S.Sign*K.Lift).Quaternion());
            Rotate(S.Arm,Thorax);
        }

        // A single rigid hilt, with a rotating cut plane. Constrain the common
        // origin to both arm reach spheres before solving either elbow.
        const FQuat Blade=FRotator(0,K.Sweep,K.Plane).Quaternion()*FRotator(K.Arc,0,0).Quaternion();
        const FVector Axis=Blade.GetAxisX();
        FVector Center=K.Hilt, Wrist[2];
        FQuat Hand[2];
        for (int32 J=0; J<2; ++J)
        {
            const auto& S=Sides[J];
            const FVector Along=-Blade.GetAxisZ();
            Hand[J]=FRotationMatrix::MakeFromXY(Axis,Along*S.Sign).ToQuat();
            Wrist[J]=Axis*(S.Sign*Spacing*.5)-Hand[J].RotateVector(Base.RotateVector(Offset(S.Grip)));
        }
        for (int32 Pass=0; Pass<8; ++Pass)
        {
            for (int32 J=0; J<2; ++J)
            {
                const auto& S=Sides[J];
                const FVector Origin=Pos(S.Arm)-Wrist[J];
                const double Reach=Offset(S.Forearm).Size()+Offset(S.Hand).Size()-1.05;
                Center=Origin+(Center-Origin).GetClampedToMaxSize(Reach);
            }
        }
        for (int32 J=0; J<2; ++J)
        {
            const auto& S=Sides[J];
            const FVector Pole=FRotator(0,K.ChestYaw*.56,0).RotateVector({-.48,S.Sign*.93,-1.});
            Limb(S.Arm,S.Forearm,S.Hand,Center+Wrist[J],Pole,Hand[J],S.Sign);
            Rotate(S.Grip,Hand[J]);
        }
        const FVector Tip=Pos("Grip_R")+Axis*60;
        MinTip=FMath::Min(MinTip,Tip.Z);
        if (Frame) PeakSpeed=FMath::Max(PeakSpeed,(Tip-LastTip).Size()*Hz/100);
        LastTip=Tip;
        Local=Ref.GetRefBonePose();
        for (int32 I=1; I<Ref.GetNum(); ++I)
        {
            if (auto* Q=Fingers.Find(I)) Local[I].SetRotation(*Q);
            else if (!Ref.GetBoneName(I).ToString().StartsWith(TEXT("Toe_")))
                Local[I]=Pose[I].GetRelativeTransform(Pose[Ref.GetParentIndex(I)]);
        }
    }
};

static bool WriteClip(USkeletalMesh* Mesh, const TArray<TArray<FTransform>>& Samples)
{
    const FString PackageName = FPackageName::ObjectPathToPackageName(FString(ClipPath));
    const FString File = FPackageName::LongPackageNameToFilename(PackageName,FPackageName::GetAssetPackageExtension());
    UPackage* Package = CreatePackage(*PackageName);
    Package->FullyLoad();
    const FName Name(*FPackageName::GetShortName(PackageName));
    UAnimSequence* Anim = FindObject<UAnimSequence>(Package,*Name.ToString());
    if (!Anim) Anim=NewObject<UAnimSequence>(Package,Name,RF_Public|RF_Standalone);
    Anim->SetSkeleton(Mesh->GetSkeleton());
    Anim->SetPreviewMesh(Mesh);
    Anim->bEnableRootMotion=false;
    IAnimationDataController& Data=Anim->GetController();
    Data.InitializeModel();
    Data.OpenBracket(FText::FromString(TEXT("Two-hand sword cut")),false);
    Data.ResetModel(false);
    Data.SetFrameRate(FFrameRate(Hz,1),false);
    Data.SetNumberOfFrames(FFrameNumber(Frames),false);
    bool Valid=true;
    const auto& Ref=Mesh->GetRefSkeleton();
    for (int32 I=0; I<Ref.GetNum(); ++I)
    {
        TArray<FVector3f> Positions, Scales;
        TArray<FQuat4f> Rotations;
        for (auto& Pose : Samples)
        {
            FQuat4f Q(Pose[I].GetRotation());
            if (!Rotations.IsEmpty() && (Rotations.Last()|Q)<0.f) Q=Q*(-1.f);
            Positions.Add(FVector3f(Pose[I].GetLocation()));
            Rotations.Add(Q);
            Scales.Add(FVector3f(Pose[I].GetScale3D()));
        }
        const FName Bone=Ref.GetBoneName(I);
        Valid &= Data.AddBoneCurve(Bone,false) && Data.SetBoneTrackKeys(Bone,Positions,Rotations,Scales,false);
    }
    Data.NotifyPopulated();
    Data.CloseBracket(false);
    if (!Valid || !FMath::IsNearlyEqual(Anim->GetPlayLength(),Frames/double(Hz),.0001)) return false;
    Anim->MarkPackageDirty();
    FSavePackageArgs Save;
    Save.TopLevelFlags=RF_Public|RF_Standalone;
    return UPackage::SavePackage(Package,Anim,*File,Save);
}

}
#endif

int32 USwordCutCommandlet::Main(const FString& Params)
{
#if WITH_EDITOR
    using namespace SwordCut;
    auto* Mesh=LoadObject<USkeletalMesh>(nullptr,MeshPath);
    if (!Mesh) return 1;
    FSolver Solver{Mesh->GetRefSkeleton()};
    if (!Solver.Init()) { UE_LOG(LogTemp,Error,TEXT("SwordCut rig mismatch")); return 2; }
    TArray<TArray<FTransform>> Poses;
    for (int32 Frame=0; Frame<=Frames; ++Frame)
    {
        Solver.Solve(Frame,Poses.AddDefaulted_GetRef());
        const auto& Pose=Poses.Last();
        for (int32 I=0; I<Pose.Num(); ++I)
        {
            if (!Pose[I].IsValid() || (Frame==Frames && !Pose[I].Equals(Poses[0][I],.0001))) return 3;
            if (I!=1 && !Pose[I].GetLocation().Equals(Solver.Ref.GetRefBonePose()[I].GetLocation(),.0001)) return 4;
            if (!Frame) continue;
            const double Delta=FMath::RadiansToDegrees(Pose[I].GetRotation().AngularDistance(Poses[Frame-1][I].GetRotation()));
            if (Delta>Solver.MaxDelta)
            {
                Solver.MaxDelta=Delta;
                Solver.PeakBone=FString::Printf(TEXT("%s @ %d"),*Solver.Ref.GetBoneName(I).ToString(),Frame);
            }
        }
    }
    UE_LOG(LogTemp,Display,TEXT("SwordCut samples=%d miss=%.5f cm min tip=%.2f cm peak=%.2f m/s max joint=%.2f degrees %s"),
        Poses.Num(),Solver.MaxMiss,Solver.MinTip,Solver.PeakSpeed,Solver.MaxDelta,*Solver.PeakBone);
    if (Solver.MaxMiss>.01 || Solver.MinTip<0) return 5;
    return WriteClip(Mesh,Poses) ? 0 : 6;
#else
    return 1;
#endif
}
