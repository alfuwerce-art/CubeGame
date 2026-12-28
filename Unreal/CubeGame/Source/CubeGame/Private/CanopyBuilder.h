#pragma once

#include "CoreMinimal.h"
#include "ProceduralMeshComponent.h"
#include "Materials/MaterialInterface.h"

namespace Canopy
{
using V = FVector;
using C = FLinearColor;
inline const V X(1,0,0), Y(0,1,0), Z(0,0,1);
constexpr double Tau = 2.0 * UE_DOUBLE_PI;
inline V Rad(double A) { return V(FMath::Cos(A), FMath::Sin(A), 0); }
inline V ToUE(V A) { return V(A.Y, A.X, A.Z); }
inline C Paint(uint32 Hex)
{
    return C::FromSRGBColor(FColor((Hex>>16)&255, (Hex>>8)&255, Hex&255));
}

// Sculpt in decimetres, X right and Y away from the viewer. Swapping the
// horizontal axes also changes the face winding to Unreal's convention.
struct FSurface
{
    TArray<V> Points, Normals;
    TArray<FColor> Colors;
    TArray<int32> Indices;
    void Vertex(V P, V N, C Tint)
    {
        Points.Add(ToUE(P)*10);
        Normals.Add(ToUE(N));
        Tint.A = 1;
        Colors.Add(Tint.ToFColor(false));
    }
    void Face(V A, V B, V D, V E, C Tint, double End=1.)
    {
        const V N = ((B-A)^(D-A)).GetSafeNormal();
        const int32 I = Points.Num();
        Vertex(A,N,Tint); Vertex(B,N,Tint);
        Vertex(D,N,Tint*End); Vertex(E,N,Tint*End);
        Indices.Append({I,I+1,I+2,I,I+2,I+3});
    }
    void Patch(V P, V U, V W, C Tint)
    {
        Face(P-U-W,P+U-W,P+U+W,P-U+W,Tint);
    }
    void Submit(UProceduralMeshComponent* M, int32 Section, UMaterialInterface* Material)
    {
        if (Points.IsEmpty()) return;
        M->CreateMeshSection(Section,Points,Indices,Normals,{},Colors,{},false);
        M->SetMaterial(Section, Material);
        UE_LOG(LogTemp, Display, TEXT("%s section %d: %d triangles"),*M->GetOwner()->GetClass()->GetName(),Section,Indices.Num()/3);
        Points.Reset(); Normals.Reset(); Colors.Reset(); Indices.Reset();
    }
};

struct FKnot { V Pos; double Radius; };
struct FPad { V Center, Size, SideTip; };
struct FCanopyBuilder : FSurface
{
    FRandomStream Dice;
    double LeafSize;
    TMap<FIntVector, uint8> Wood;
    TArray<FPad> Pads;
    FCanopyBuilder(int32 Seed, float InScale) : Dice(Seed), LeafSize(InScale) {}
    double R(double A=0., double B=1.) { return A+(B-A)*Dice.FRand(); }

    // Union the root flares, trunk and forks before surfacing. The stored
    // grain direction follows the dominant axis of each segment.
    void Limb(std::initializer_list<FKnot> Path, bool bAllowBelowGround=false)
    {
        FKnot A = *Path.begin();
        for (auto It=Path.begin()+1; It!=Path.end(); ++It)
        {
            const FKnot B=*It;
            const V D=B.Pos-A.Pos, Abs=D.GetAbs();
            uint8 Grain = Abs.Z>=FMath::Max(Abs.X,Abs.Y)*.84 ? 2 : (Abs.X>Abs.Y ? 0 : 1);
            const int32 Steps=FMath::CeilToInt(D.Size()*2.2);
            for (int32 I=0; I<=Steps; ++I)
            {
                const double T=double(I)/Steps;
                V P=A.Pos+D*T;
                const double Radius=FMath::Lerp(A.Radius,B.Radius,T);
                const int32 H=FMath::CeilToInt(Radius);
                FIntVector Mid=FIntVector(FMath::RoundToInt(P.X), FMath::RoundToInt(P.Y), FMath::RoundToInt(P.Z));
                for(int32 U=-H; U<=H; ++U)
                for(int32 W=-H; W<=H; ++W)
                for(int32 L=-H; L<=H; ++L)
                {
                    const FIntVector J=Mid+FIntVector(U,W,L);
                    if (J.Z<0 && !bAllowBelowGround) continue;
                    const V Delta=(V(J)-P).GetAbs();
                    if(Delta.GetMax()<=Radius && Delta.SizeSquared()<=Radius*Radius*1.14)
                        Wood.Add(J,Grain);
                }
            }
            A=B;
        }
    }

    // Integer noise sampled in the local grain frame. Adjacent clusters
    // share a palette, but the pattern never repeats on a fixed tile.
    static uint32 Fleck(int32 I,int32 J,int32 Salt)
    {
        uint32 H=uint32(I)*0x9e3779b9u ^ uint32(J)*0x85ebca6bu ^ uint32(Salt)*0xc2b2ae35u;
        H=(H^(H>>16))*0x7feb352du;
        H=(H^(H>>15))*0x846ca68bu;
        return H^(H>>16);
    }

    // A projective flare keeps every straight edge straight, including
    // borders where several narrow colour strips meet a single large face.
    // The face merger stops at the fixed plane (top of voxel layer 14).
    void SettleRoots()
    {
        constexpr double Collar=145.;
        for(V& P : Points)
        {
            if(P.Z<Collar) P/=1.+.00039*(P.Z-Collar);
        }
        for(int32 I=0;I<Points.Num();I+=4)
        {
            if(Points[I].Z>=Collar && Points[I+2].Z>=Collar) continue;
            const V N=((Points[I+2]-Points[I])^(Points[I+1]-Points[I+3])).GetSafeNormal();
            for(int32 J=0;J<4;++J) Normals[I+J]=N;
        }
    }

    // Each blade folds along a raised midrib, with broad shoulders and a
    // clipped tip. The vertex-colour material is two-sided.
    void Blade(V P, V D, V Across, V Normal, C Tint)
    {
        V End=P+D-Normal*(D.Size()*.16);
        const V Mid=P+D*.57+Normal*(D.Size()*.14);
        for(double K : {-1.,1.})
        {
            const V A=P+Across*(.19*K), B=P+D*.54+Across*K;
            const V Tip=End+Across*(K*.52);
            if(K>0)
            {
                Face(P,A,B,Mid,Tint*.67f,1.53);
                Face(Mid,B,Tip,End,Tint,1.21);
            }
            else
            {
                Face(A,P,Mid,B,Tint*.55f,1.54);
                Face(B,Mid,End,Tip,Tint*.87f,1.25);
            }
        }
    }
    void Rosette(V P,V N,double Size,C Tint)
    {
        // Top and underside spread around the vertical axis. Side clusters
        // fan in the horizontal plane, always out of the occupied voxel.
        const bool bSide=N.Z==0;
        const V Tangent=Z^N;
        const double Phase=R(0,Tau);
        int32 Count=Dice.RandRange(5,7);
        for(int32 I=0; I<Count; ++I)
        {
            const double T=Phase+I*Tau/Count+R(-.15,.15);
            const double Spread=2.*I/(Count-1)-1.;
            const double Azimuth=Spread*1.35+.14*FMath::Sin(T);
            const V Ray=bSide ? N*FMath::Cos(Azimuth)+Tangent*FMath::Sin(Azimuth) : Rad(T);
            const double H=Size*R(.78,1.18);
            const double Drop=R(.12,.63)+.095*FMath::Cos(T*2.);
            const double Slope=bSide ? -Drop : (N.Z>0 ? .17+.23*Drop : -Drop-.08);
            const V D=(Ray+Z*Slope)*H;
            // Stagger the attachment heights on the side face. Bank each
            // blade around its own axis so flat tiers do not reveal the grid.
            const double Bank=(bSide ? .96 : .39)*FMath::Sin(2.4*T+Phase);
            const V Axis=D.GetSafeNormal();
            const V Flat=Ray^Z;
            const V Width=Flat*FMath::Cos(Bank)+(Axis^Flat)*FMath::Sin(Bank);
            const V Fold=Width^Axis;
            V Root=P;
            if (bSide)
            {
                const double CellHeight=FMath::RoundToDouble(P.Z/CrownStep)*CrownStep;
                Root.Z=CellHeight+FMath::Clamp(.53*(P.Z-CellHeight)+.91*FMath::Sin(T+.8)+.39,-1.3,1.33);
            }
            Blade(Root,D,Width*H*R(.32,.49),Fold,Tint*float(R(.90,1.10)));
        }
    }
    static constexpr double CrownStep=2.85;
    void Crown(C Shadow, C Midtone, C Highlight, TArray<V>* HangingTips=nullptr)
    {
        // Layer low domes with offset scallops. Only expose foliage on the
        // exterior of the union, even where adjacent boughs overlap.
        constexpr double S=CrownStep;
        TMap<FIntVector,double> Mass;
        for(const auto& Pad: Pads)
        {
            const V E=Pad.Size, P=Pad.Center;
            auto Dome=[&](V Center,V Radius)
            {
                const FIntVector Mid=FIntVector(Center/S);
                int32 H=FMath::CeilToInt(Radius.GetMax()/S)+1;
                for(int32 I=-H; I<=H; ++I)
                for(int32 J=-H; J<=H; ++J)
                for(int32 K=-H; K<=H; ++K)
                {
                    const FIntVector Index=Mid+FIntVector(I,J,K);
                    const V Q=(V(Index)*S-Center)/Radius;
                    if(Q.SizeSquared()>R(.91,1.14)) continue;
                    double& Light=Mass.FindOrAdd(Index);
                    Light=FMath::Max(Light,FMath::Clamp(.42+Q.Z*.48-.19*Q.X,.04,1.));
                }
            };
            Dome(P,E*V(1.03,1.04,1.13));
            Dome(Pad.SideTip,E*V(.66,.65,.82));
            for(int32 I=0; I<9; ++I)
            {
                const double T=Tau*I/9.+R(-.17,.17);
                Dome(P+Rad(T)*E*R(.57,.90)+Z*R(-2.6,2.65), E*V(R(.32,.54),R(.34,.55),R(.68,1.12)));
            }
        }
        const FIntVector Dirs[]={{1,0,0},{-1,0,0},{0,1,0},{0,-1,0},{0,0,1},{0,0,-1}};
        for(const auto& Cell : Mass)
        {
            V P=V(Cell.Key)*S;
            // Filter exposure inside the occupied crown only. A neighbouring
            // dome should never introduce a new hue at its intersection.
            double Sum=Cell.Value*2., Weight=2.;
            for (const auto& Offset : Dirs)
            {
                if (const double* Adjacent=Mass.Find(Cell.Key+Offset))
                {
                    Sum+=*Adjacent;
                    Weight+=1.;
                }
            }
            const double H=Sum/Weight;
            const C Green=H<.55 ? FMath::Lerp(Shadow,Midtone,float(H/.55))
                                : FMath::Lerp(Midtone,Highlight,float((H-.55)/.45));
            // Pendant shoots can only start on the exposed lower rim.
            if (HangingTips && !Mass.Contains(Cell.Key-FIntVector(0,0,1)))
            {
                for (int32 I=0; I<4; ++I)
                    if (!Mass.Contains(Cell.Key+Dirs[I]))
                    {
                        HangingTips->Add(P+(V(Dirs[I])-Z)*(.5*S));
                        break;
                    }
            }
            for(auto Dir: Dirs)
            {
                if(Mass.Contains(Cell.Key+Dir)) continue;
                V N(Dir), A=N.Z==0 ? Z : X, B=N^A;
                V Base=P+N*(S*.5);
                Patch(Base,A*(S*.501),B*(S*.501), Green*float(R(.43,.55)));
                V Origin=Base+N*.04+A*R(-.74,.74)+B*R(-.74,.74);
                Rosette(Origin,N,R(1.46,2.13)*LeafSize,Green*float(R(.89,1.11)));
                if(R()<.26 && N.Z>=0)
                    Rosette(Base+A*.98-B*.96,N,1.19*LeafSize,Green*1.06f);
            }
        }
    }
};

inline void PrepareMesh(AActor* Owner, TObjectPtr<UProceduralMeshComponent>& Mesh)
{
    if (!IsValid(Mesh))
    {
        // Never serialize the derived vertex arrays into a map or undo buffer.
        Mesh = NewObject<UProceduralMeshComponent>(Owner, NAME_None,
            RF_Transient | RF_DuplicateTransient | RF_TextExportTransient);
        Mesh->SetupAttachment(Owner->GetRootComponent());
        Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Mesh->SetGenerateOverlapEvents(false);
        Mesh->RegisterComponent();
    }
    Mesh->ClearAllMeshSections();
}
}
