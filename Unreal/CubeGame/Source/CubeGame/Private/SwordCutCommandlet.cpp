#include "SwordCutCommandlet.h"

#if WITH_EDITOR
#include "SwordCut.h"
#include "Engine/SkeletalMesh.h"
#include "Tools/ControlRigPose.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimData/IAnimationDataController.h"
#include "UObject/SavePackage.h"
#include "Rendering/SkeletalMeshModel.h"
#include "Rendering/SkeletalMeshLODModel.h"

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
//      pelvis          twist      flex/tilt  shrug   hilt         blade angles
    {  0, { 0, 0,23},  12, 14,    5,  0,  0, {25,  6,43},  68, 11,   0},
    {  7, {-1, 2,21},  17, 15,    9,  2, -2, {26,  6,40},  63, 10,   0},
    { 15, {-4, 5,19},  33, 30,   13,  5,  0, {24, 14,42},  52, 16,   3},
    { 22, {-6, 7,22},  43, 52,    7,  9,  6, {18, 24,52},  71, 23,   1},
    { 28, {-6, 7,23},  42, 64,    0, 11, 12, {11, 29,61}, 103, 30,   0},
    { 34, {-3, 5,20},  31, 69,   -5, 12, 15, { 8, 30,63}, 133, 34,   0},
    { 38, { 3, 2,21},   9, 56,   -4, 10, 14, {17, 29,64}, 146, 34,   0},
    { 41, { 8, 0,22}, -13, 33,    4,  7, 11, {29, 22,61}, 119, 36,  -1},
    { 44, {13,-4,21}, -32,  0,   16,  1,  6, {42,  5,50},  58, 39,  -3},
    { 47, {16,-7,19}, -47,-33,   28, -6,  1, {45,-16,35},  -2, 46,  -8},
    { 50, {18,-8,17}, -56,-58,   34,-12, -3, {37,-29,29}, -31, 56, -28},
    { 54, {19,-8,18}, -63,-80,   31,-15, -4, {24,-35,27}, -39, 66, -60},
    { 59, {18,-7,20}, -65,-95,   23,-12, -2, {15,-36,31}, -29, 57, -84},
    { 65, {17,-5,22}, -57,-98,   15, -7,  2, {10,-34,35}, -22, 52,-105},
    { 71, {16,-5,21}, -45,-88,   12, -4,  2, {13,-33,38}, -15, 47,-103},
    { 78, {14,-6,19}, -27,-63,   12, -3, -1, {24,-33,36}, -14, 38, -68},
    { 86, {10,-4,21},  -6,-34,   14, -4, -2, {32,-23,34}, -17, 33, -47},
    { 94, { 3, 2,20},  13, -7,    9, -1,  0, {31, -8,37},  -5, 17, -23},
    {102, {-2, 5,22},  20, 14,    5,  3,  2, {25,  5,43},  37, 10,  -1},
    {111, {-1, 2,24},  16, 20,    2,  2,  2, {24,  9,46},  69, 13,   2},
    {117, { 0, 0,22},  11, 14,    6,  0,  0, {25,  6,42},  74, 11,   0},
    {126, { 0, 0,23},  12, 14,    5,  0,  0, {25,  6,43},  68, 11,   0}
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
    double Drop=0, MaxMiss = 0, MinTip = 999, PeakSpeed = 0, MaxDelta = 0;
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
        const FStep Steps[2]={StepAt(Frame,false),StepAt(Frame,true)};
        // Protect leg length on push-off and during the two recovery steps.
        for (int32 J=0; J<2; ++J)
        {
            const auto& S=Sides[J];
            const FVector D=Pelvis.RotateVector(Base.RotateVector(Offset(S.Thigh)));
            const double Reach=Offset(S.Calf).Size()+Offset(S.Foot).Size()-.5;
            const double Rise=FMath::Sqrt(FMath::Max(0.,Reach*Reach-(Hip+D-Steps[J].Ankle).SizeSquared2D()));
            Hip.Z=FMath::Min(Hip.Z,Steps[J].Ankle.Z+Rise-D.Z);
        }
        Drop=FMath::Max(Drop,K.Hip.Z-Hip.Z);
        Pose[Id("Pelvis")]=FTransform(Pelvis*Base,Hip);
        Rotate("Spine",FQuat::Slerp(Pelvis,Thorax,.62));
        Rotate("Chest",Thorax);
        // Keep the target in sight during the load. The head follows the impact
        // late and leads the shoulders out of the follow-through.
        const FBeat Lag=Sample(FMath::Max(0,Frame-3));
        const double LagLean=FMath::Lerp(Lag.Lean,K.Lean,Ease(Frame,110,Frames));
        const double LagBank=FMath::Lerp(Lag.Bank,K.Bank,Ease(Frame,110,Frames));
        const double Turn=Ease(Frame,43,59)-Ease(Frame,65,84);
        const double Nod=Ease(Frame,45,53)-Ease(Frame,53,66);
        const FQuat Look=FRotator(-LagLean*.36-5.*Nod,
            K.ChestYaw*.23-21.*Turn,-LagBank*.29).Quaternion();
        Rotate("Neck",FQuat::Slerp(Thorax,Look,.62));
        Rotate("Head",Look);
        for (int32 J=0; J<2; ++J)
        {
            const auto& S=Sides[J];
            Rotate(S.Thigh,Pelvis);
            const FQuat Foot=Steps[J].Rotation;
            const FVector Knee=FRotator(0,.55*Foot.Rotator().Yaw+.45*K.HipYaw,0).RotateVector({1,.42*S.Sign,0});
            Limb(S.Thigh,S.Calf,S.Foot,Steps[J].Ankle,Knee,Foot);
            // Let the shoulders reach past the ribs as the blade unwinds at the far side.
            const double Brake=Ease(Frame,67,77)-Ease(Frame,78,88);
            const double ReachAngle=30.+FMath::Abs(K.ChestYaw)*.12+Brake*(J ? 4. : 8.);
            Rotate(S.Clavicle,Thorax*FRotator(0.,-S.Sign*ReachAngle,-S.Sign*K.Lift).Quaternion());
            Rotate(S.Arm,Thorax);
        }

        // A single rigid hilt, with a rotating cut plane. Constrain the common
        // origin to both arm reach spheres before solving either elbow.
        const FQuat Blade=FRotator(0,K.Sweep,K.Plane).Quaternion()*FRotator(K.Arc,0,0).Quaternion();
        const FVector Axis=Blade.GetAxisX();
        FVector Center=K.Hilt, Wrist[2];
        const FVector Front=Thorax.GetAxisX();
        const double MinDepth=10.4+FMath::Max(0.,Axis|Front)*11.;
        Center+=Front*FMath::Max(0.,MinDepth-((Center-Pos("Chest"))|Front));
        FQuat Hand[2];
        for (int32 J=0; J<2; ++J)
        {
            const auto& S=Sides[J];
            const double Roll=FMath::Clamp((40.-K.Arc)/70.,0.,1.)*33.;
            const FVector Along=FQuat(Axis,FMath::DegreesToRadians(Roll)).RotateVector(-Blade.GetAxisZ());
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
                const FVector ToGrip=Center-Origin;
                const double D=ToGrip.Size();
                // Blend into the reach limit on the first pass to avoid a locked elbow.
                if (Pass==0 && D>Reach-2.)
                {
                    const double U=FMath::Clamp((Reach+2.-D)/4.,0.,1.);
                    Center=Origin+ToGrip*((Reach-2.*U*U)/D);
                }
                else Center=Origin+ToGrip.GetClampedToMaxSize(Reach);
            }
        }
        for (int32 J=0; J<2; ++J)
        {
            const auto& S=Sides[J];
            // Flare the lower elbow through the lift to clear the counterweight.
            const double Flare=J==0 ? FMath::Exp(-FMath::Square((Frame-27.)/5.)) : 0.;
            const FVector Pole=FRotator(0,K.ChestYaw*.83,0).RotateVector({-.16,S.Sign*(1.35+Flare*.43),-.84+Flare*.52});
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

// Check the skinned LOD0 against the sword and floor, including the fingers.
// Only deliberate hand/handle contact is excluded. No physics asset is needed.
static bool CheckSurface(USkeletalMesh* Mesh,const FSolver& Solver,const TArray<TArray<FTransform>>& Poses)
{
    const auto* Model=Mesh->GetImportedModel();
    if (!Model || Model->LODModels.IsEmpty()) return false;
    const auto& LOD=Model->LODModels[0];
    const auto& Ref=Solver.Ref;
    TArray<FTransform> World, Skin;
    World.SetNum(Ref.GetNum());
    Skin.SetNum(Ref.GetNum());
    TSet<int32> Hands;
    for (const FSide& Side : Sides) Hands.Add(Solver.Id(Side.Hand));
    for (const auto& Pair : Solver.Fingers) Hands.Add(Pair.Key);
    int32 HitFrames=0, Count=0;
    double Floor=999;
    FString Hits;
    for (int32 Frame=0; Frame<Poses.Num(); ++Frame)
    {
        for (int32 I=0; I<Ref.GetNum(); ++I)
        {
            World[I]=Poses[Frame][I]*(I ? World[Ref.GetParentIndex(I)] : FTransform(Solver.Base));
            Skin[I]=FTransform(Solver.Base)*Solver.Rest[I].Inverse()*World[I];
        }
        const FVector Lead=World[Solver.Id("Grip_R")].GetLocation();
        const FVector Axis=(Lead-World[Solver.Id("Grip_L")].GetLocation()).GetSafeNormal();
        const FVector Edge=World[Solver.Id("Hand_R")].TransformVector(-FVector::ForwardVector);
        const FQuat Inv=FRotationMatrix::MakeFromZX(Axis,Edge).ToQuat().Inverse();
        TSet<FString> Inside;
        for (const auto& Section : LOD.Sections)
        {
            for (const auto& Vertex : Section.SoftVertices)
            {
                if (!Frame) ++Count;
                FVector P(0);
                double Total=0.;
                for (int32 J=0; J<MAX_TOTAL_INFLUENCES; ++J)
                {
                    const double Weight=Vertex.InfluenceWeights[J];
                    if (!Weight) continue;
                    const int32 Bone=Section.BoneMap[Vertex.InfluenceBones[J]];
                    P+=Weight*Skin[Bone].TransformPosition(FVector(Vertex.Position));
                    Total+=Weight;
                }
                if (!Total) return false;
                P/=Total;
                Floor=FMath::Min(Floor,P.Z);
                const FVector V=Inv.RotateVector(P-Lead);
                const int32 Major=Section.BoneMap[Vertex.InfluenceBones[0]];
                const double X=FMath::Abs(V.X), Y=FMath::Abs(V.Y);
                if ((V.Z>6.5 && V.Z<60 && X<2.34 && Y<.68)
                    || (V.Z>3.775 && V.Z<5.425 && X<8.5 && Y<1.35)
                    || (V.Z>3.7 && V.Z<6.9 && X<2.7 && Y<1.6)
                    || (V.Z>4.75 && V.Z<6.35 && X>7.075 && X<8.725 && Y<1.35)
                    || (V.Z>-15.2 && V.Z<-12.8 && X<1.55 && Y<1.55)
                    || (!Hands.Contains(Major) && V.Z>-13.5 && V.Z<4.5 && X<.98 && Y<.98))
                    Inside.Add(Ref.GetBoneName(Major).ToString()+(V.Z< -12.8 ? TEXT(".pommel") : V.Z<3.78 ? TEXT(".hilt") : V.Z<5.43 ? TEXT(".guard") : TEXT(".blade")));
            }
        }
        if (!Inside.IsEmpty())
        {
            ++HitFrames;
            Hits+=FString::FromInt(Frame);
            for (auto N : Inside) Hits+=TEXT(" ")+N;
            Hits+=TEXT("\n");
        }
    }
    FFileHelper::SaveStringToFile(Hits,*(FPaths::ProjectSavedDir()/TEXT("SwordCutContacts.txt")));
    UE_LOG(LogTemp,Display,TEXT("SwordCut LOD0 vertices=%d contact frames=%d floor=%.4f cm"),Count,HitFrames,Floor);
    return Count>0 && !HitFrames && Floor>-.05;
}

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
            if (!Pose[I].IsValid() || (Frame==Frames && !Pose[I].Equals(Poses[0][I],.0001)))
            {
                UE_LOG(LogTemp,Error,TEXT("SwordCut invalid pose or seam on %s at frame %d"),*Solver.Ref.GetBoneName(I).ToString(),Frame);
                return 3;
            }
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
    UE_LOG(LogTemp,Display,TEXT("SwordCut samples=%d miss=%.5f cm leg correction=%.2f cm min tip=%.2f cm peak=%.2f m/s max joint=%.2f degrees %s"),
        Poses.Num(),Solver.MaxMiss,Solver.Drop,Solver.MinTip,Solver.PeakSpeed,Solver.MaxDelta,*Solver.PeakBone);
    if (!CheckSurface(Mesh,Solver,Poses)) return 7;
    if (Solver.MaxMiss>.01 || Solver.MinTip<0 || Solver.MaxDelta>30) return 5;
    return WriteClip(Mesh,Poses) ? 0 : 6;
#else
    return 1;
#endif
}
