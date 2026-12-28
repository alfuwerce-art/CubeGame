// Opt-in review in an empty game world. No input bindings, combat hooks or map edits.
#include "CoreMinimal.h"
#if WITH_EDITOR
#include "Animation/AnimSequence.h"
#include "Animation/SkeletalMeshActor.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/PointLight.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "KismetProceduralMeshLibrary.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"
#include "UnrealClient.h"
#include "SwordCut.h"

namespace SwordCut
{
// All dimensions are in the mannequin's original centimetres.
struct FBoxes
{
    TArray<FVector> P, N;
    TArray<int32> Indices;
    TArray<FColor> Colors;
    TArray<FVector2D> UV;
    TArray<FProcMeshTangent> T;

    void Box(FVector Center, FVector Size, FColor Tint, double Yaw=0.)
    {
        TArray<FVector> V, Normals;
        TArray<int32> Faces;
        TArray<FVector2D> Tex;
        TArray<FProcMeshTangent> Tangents;
        UKismetProceduralMeshLibrary::GenerateBoxMesh(Size*.5, V, Faces, Normals, Tex, Tangents);
        const FRotator Rotation(0., Yaw, 0.);
        for (int32 I : Faces) Indices.Add(P.Num()+I);
        for (int32 I=0; I<V.Num(); ++I)
        {
            P.Add(Center+Rotation.RotateVector(V[I]));
            N.Add(Rotation.RotateVector(Normals[I]));
            T.Add(FProcMeshTangent(Rotation.RotateVector(Tangents[I].TangentX), false));
            Colors.Add(Tint);
        }
        UV.Append(Tex);
    }

    UProceduralMeshComponent* Spawn(UWorld* World, UMaterialInterface* Material)
    {
        auto* Owner = World->SpawnActor<AActor>();
        auto* Part = NewObject<UProceduralMeshComponent>(Owner);
        Owner->SetRootComponent(Part);
        Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Part->RegisterComponent();
        Part->CreateMeshSection(0,P,Indices,N,UV,Colors,T,false);
        Part->SetMaterial(0,Material);
        return Part;
    }
};

static UProceduralMeshComponent* MakeSword(UWorld* World, UMaterialInterface* Material)
{
    FBoxes Model;
    const FColor Brass(201,105,24), Steel(120,169,196), Edge(211,236,255);
    Model.Box({0,0,-4.5},{1.85,1.85,18},FColor(35,12,8));
    for (int32 I=0; I<8; ++I)
        Model.Box({0,0,2.-2*I},{1.96,1.96,.28},FColor(78,36,16));
    Model.Box({0,0,-14},{3.1,3.1,2.4},Brass);
    Model.Box({0,0,4.6},{17,2.7,1.65},Brass);
    Model.Box({0,0,5.3},{5.4,3.2,3.2},FColor(91,44,13));
    for (double Sign : {-1.,1.})
    {
        Model.Box({Sign*7.9,0,5.55},{1.65,2.7,1.6},Brass);
        Model.Box({Sign*1.98,0,30.5},{.7,.78,48},Edge);
    }
    Model.Box({0,0,31},{3.3,1.25,50},Steel);
    Model.Box({0,0,26},{.55,1.35,37},FColor(43,83,109));
    Model.Box({0,0,57},{2.5,1.03,2},Edge);
    Model.Box({0,0,59},{1.35,.8,2},Edge);
    return Model.Spawn(World,Material);
}

static void Stage(UWorld* World, UMaterialInterface* Material)
{
    FBoxes Floor;
    Floor.Box({0,0,-2.1},{8000,8000,4},FColor(15,26,40));
    // Broken rings give a fixed point of reference for the planted feet.
    for (int32 I=0; I<96; ++I)
    {
        double Yaw = 3.75*I;
        const FVector D = FRotator(0,Yaw,0).Vector();
        Floor.Box(D*78-FVector(0,0,.05),{.46,4.98,.08},FColor(42,72,86),Yaw);
        if (I%4==0)
            Floor.Box(D*74-FVector(0,0,.05),{I%24==0 ? 5. : 1.8,.58,.08},FColor(159,92,42),Yaw);
    }
    Floor.Spawn(World,Material);
    auto* Key = World->SpawnActor<ADirectionalLight>();
    auto* Sun = CastChecked<UDirectionalLightComponent>(Key->GetLightComponent());
    Sun->SetMobility(EComponentMobility::Movable);
    Key->SetActorRotation(FRotator(-56,142,0));
    Sun->SetIntensity(6.5f);
    Sun->SetLightColor(FLinearColor(1.f,.88f,.76f));
    auto Fill = [World](FVector Position, FLinearColor Color, float Power)
    {
        auto* Actor = World->SpawnActor<APointLight>();
        auto* Light = CastChecked<UPointLightComponent>(Actor->GetLightComponent());
        Light->SetMobility(EComponentMobility::Movable);
        Actor->SetActorLocation(Position);
        Light->SetAttenuationRadius(600.f);
        Light->SetCastShadows(false);
        Light->SetLightColor(Color);
        Light->SetIntensity(Power);
    };
    Fill({95,-140,115},FLinearColor(.53f,.78f,1.f),9.f);
    Fill({-100,-20,142},FLinearColor(.44f,.76f,1.f),24.f);
}

struct FReview
{
    USkeletalMeshComponent* Body;
    UCapsuleComponent* Capsule;
    UProceduralMeshComponent* Sword;
    ACameraActor* Camera;
    int32 Frame = -42, Angle = 0, Step = 1;
    bool bRecord = false, bInitialised=false;
    double Time = 0, MaxGrip = 0, MaxRoot = 0, MaxCapsule = 0, MaxFoot = 0, MinTip = 999;
    FVector Feet[2], Root;
    FTransform InitialCapsule;

    void SetCamera()
    {
        const FVector Directions[] = {{.82,-.68,.29},{1,0,.19},{0,1,.19},{-1,0,.19},{-1,.37,.45}};
        const FVector Aim(6,0,58);
        const FVector Offset = Directions[Angle].GetSafeNormal()*(Angle==4 ? 235 : 255);
        Camera->SetActorLocationAndRotation(Aim+Offset,(-Offset).Rotation());
    }

    void Tick(UWorld* World, float Dt)
    {
        if (World!=Body->GetWorld() || Angle>=5) return;
        if (Frame>Frames && Angle<5)
        {
            UE_LOG(LogTemp, Display, TEXT("SwordCut view=%d max grip=%.4f root=%.4f capsule=%.4f foot=%.4f min tip=%.3f cm"),
                Angle, MaxGrip, MaxRoot, MaxCapsule, MaxFoot, MinTip);
            if (++Angle==5)
            {
                if (bRecord) { FPlatformMisc::RequestExit(false); return; }
                Angle=0;
            }
            SetCamera();
            Frame=-8;
        }
        // Real-time for interactive review. Capture at deterministic sample times even on a slow GPU.
        if (bRecord)
        {
            Body->SetPosition(FMath::Max(0,Frame)/float(Hz),false);
            Body->TickAnimation(0.f,false);
            Body->RefreshBoneTransforms();
        }
        const FVector Lead = Body->GetSocketLocation(TEXT("Grip_R"));
        const FVector Rear = Body->GetSocketLocation(TEXT("Grip_L"));
        const FVector Axis = (Lead-Rear).GetSafeNormal();
        const FVector Edge = Body->GetSocketQuaternion(TEXT("Hand_R")).RotateVector(-FVector::ForwardVector);
        Sword->SetWorldLocationAndRotation(Lead,FRotationMatrix::MakeFromZX(Axis,Edge).Rotator());
        if (Frame==0 || !bInitialised)
        {
            bInitialised=true;
            Root=Body->GetSocketLocation(TEXT("Root"));
            InitialCapsule=Capsule->GetComponentTransform();
            Feet[0]=Body->GetSocketLocation(TEXT("Foot_L"));
            Feet[1]=Body->GetSocketLocation(TEXT("Foot_R"));
        }
        if (Frame>=0)
        {
            MaxGrip=FMath::Max(MaxGrip,FMath::Abs((Lead-Rear).Size()-Spacing));
            MaxRoot=FMath::Max(MaxRoot,(Body->GetSocketLocation(TEXT("Root"))-Root).Size());
            MaxCapsule=FMath::Max(MaxCapsule,(Capsule->GetComponentLocation()-InitialCapsule.GetLocation()).Size());
            MaxFoot=FMath::Max3(MaxFoot,(Feet[0]-Body->GetSocketLocation(TEXT("Foot_L"))).Size(),
                (Feet[1]-Body->GetSocketLocation(TEXT("Foot_R"))).Size());
            MinTip=FMath::Min(MinTip,(Lead+Axis*60).Z);
            if (bRecord)
            {
                const FString File = FString::Printf(TEXT("SwordCut/%d_%03d.png"),Angle,Frame);
                FScreenshotRequest::RequestScreenshot(FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()/File),false,false);
            }
        }
        if (bRecord) Frame+=Frame<0 ? 1 : Step;
        else
        {
            Time+=Dt;
            if (Time>2*Frames/double(Hz)) { Frame=Frames+1; Time=0; }
            else Frame=FMath::RoundToInt(FMath::Fmod(Time,Frames/double(Hz))*Hz);
        }
    }
};

static void Review(UWorld* World)
{
    if (!World || !World->IsGameWorld() || !World->GetMapName().EndsWith(TEXT("Entry"))) return;
    auto* PC = World->GetFirstPlayerController();
    auto* Mesh = LoadObject<USkeletalMesh>(nullptr,MeshPath);
    auto* Clip = LoadObject<UAnimSequence>(nullptr,ClipPath);
    auto* Display = LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/CubeGame/Materials/M_CubeReviewDisplay.M_CubeReviewDisplay"));
    auto* Paint = LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/CubeGame/Materials/M_CubeVertexColor.M_CubeVertexColor"));
    if (!PC || !Mesh || !Clip || !Display || !Paint || Clip->GetSkeleton()!=Mesh->GetSkeleton())
    {
        UE_LOG(LogTemp,Error,TEXT("SwordCut review needs the mannequin, clip, materials and player controller"));
        return;
    }
    if (PC->GetPawn()) PC->GetPawn()->SetActorHiddenInGame(true);
    PC->UnPossess();
    Stage(World,Paint);
    FReview R{};
    R.bRecord=FParse::Param(FCommandLine::Get(),TEXT("CutCapture"));
    R.Step=FParse::Param(FCommandLine::Get(),TEXT("CutDraft")) ? 5 : 1;
    R.Sword=MakeSword(World,Paint);
    auto* Actor=World->SpawnActor<AActor>();
    R.Capsule=NewObject<UCapsuleComponent>(Actor);
    Actor->SetRootComponent(R.Capsule);
    R.Capsule->InitCapsuleSize(21,44);
    R.Capsule->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    R.Capsule->RegisterComponent();
    Actor->SetActorLocation(FVector(0,0,44));
    R.Body=NewObject<USkeletalMeshComponent>(Actor);
    R.Body->SetupAttachment(R.Capsule);
    R.Body->SetRelativeLocation(FVector(0,0,-44));
    R.Body->SetRelativeRotation(MeshToStage);
    R.Body->SetSkeletalMeshAsset(Mesh);
    R.Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    R.Body->RegisterComponent();
    for (int32 I=0; I<R.Body->GetNumMaterials(); ++I) R.Body->SetMaterial(I,Display);
    R.Body->PlayAnimation(Clip,true);
    if (R.bRecord) R.Body->Stop();
    R.Camera=World->SpawnActor<ACameraActor>();
    auto* Lens=R.Camera->GetCameraComponent();
    Lens->SetFieldOfView(52);
    Lens->bConstrainAspectRatio=false;
    auto& Post=Lens->PostProcessSettings;
    Post.bOverride_AutoExposureMethod=true;
    Post.AutoExposureMethod=AEM_Manual;
    Post.bOverride_AutoExposureApplyPhysicalCameraExposure=true;
    Post.AutoExposureApplyPhysicalCameraExposure=false;
    Post.bOverride_AutoExposureBias=true;
    Post.AutoExposureBias=0;
    R.SetCamera();
    PC->SetViewTarget(R.Camera);
    IFileManager::Get().MakeDirectory(*(FPaths::ProjectSavedDir()/TEXT("SwordCut")),true);
    FWorldDelegates::OnWorldPostActorTick.AddWeakLambda(R.Body,
        [R](UWorld* W,ELevelTick,float Dt) mutable { R.Tick(W,Dt); });
    UE_LOG(LogTemp,Display,TEXT("SwordCut started, %.3f s"),Clip->GetPlayLength());
}

static FAutoConsoleCommand ReviewCommand(TEXT("Cube.SwordReview"),
    TEXT("Review the two-hand strike on the Entry map in standalone game."),
    FConsoleCommandWithWorldDelegate::CreateStatic(Review));
}
#endif
