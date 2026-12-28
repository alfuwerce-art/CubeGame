#include "CanopyBirch.h"
#include "CanopyBuilder.h"
#include "UObject/ConstructorHelpers.h"

namespace Birch
{
using namespace Canopy;

struct FCarver : FCanopyBuilder
{
    const ECanopyBirchForm Form;
    FCarver(int32 Seed, float InScale, ECanopyBirchForm InForm)
        : FCanopyBuilder(Seed,InScale), Form(InForm) {}

    void Roots()
    {
        Limb({{{0,0,0},5.1},{{-.8,.2,-4},3.3},{{.8,1,-9},1.7},{{3,1,-14},.96}},true);
        for (int32 I=0; I<8; ++I)
        {
            const V A=Rad(.29+Tau*I/8+R(-.15,.15)), Side=(Z^A)*(I%2 ? 1. : -1.);
            const double Reach=R(14.,21.);
            const V Knee=A*7+Side+Z*1.6, Fork=A*(Reach*.72)+Side*2-Z*.6;
            Limb({{A*2+Z*R(6.,12.),1.8},{A*4+Z*3.4,2.1},{Knee,1.8},{Fork,1.38},
                  {A*Reach-Z*3,1.12},{A*(Reach+2)+Side*2-Z*R(7.,11.),.96}},true);
            Limb({{Knee,1.35},{A*8-Side*2-Z*4,1.17},{A*11-Side*3-Z*R(8.,13.),.94}},true);
            if (I%2==0)
                Limb({{Fork,1.08},{Fork+Side*5+A*3-Z*5,.95}},true);
        }
    }

    // A branch rises from the leader, arches out and forks before the spray.
    void Bough(V Base, V Tip, double Width, V Extent)
    {
        const V Out=(Tip-Base).GetSafeNormal2D();
        const V Side=(Z^Out)*(R()<.5 ? -1. : 1.);
        const V Elbow=FMath::Lerp(Base,Tip,.38)+Z*3.8+Side*1.5;
        const V Arch=FMath::Lerp(Base,Tip,.72)+Z*3.1-Side*1.2;
        const V Fork=Arch+Side*Extent.Y*.89+Out*2.-Z*R(1.,4.);
        Limb({{Base,Width},{Elbow,Width*.81},{Arch,1.04},{Tip,.94}});
        Limb({{Elbow,1.13},{Fork,.94}});
        Pads.Add({Tip,Extent,Fork});
    }

    // Narrow root fan and a single flexible leader, with short, open tiers.
    void YoungSkeleton()
    {
        Limb({{{0,0,0},3.6},{{1,0,10},2.75},{{.4,1,25},2.31},
              {{-1,1,39},1.95},{{-3,0,51},1.62},{{-2,-1,65},1.35},
              {{-5,0,76},1.1},{{-7,1,84},.94}});
        Limb({{{0,0,0},3.4},{{-1,0,-4},2.1},{{1,1,-9},1.12},{{3,1,-11},.94}},true);
        for (int32 I=0; I<6; ++I)
        {
            const V A=Rad(.35+Tau*I/6+R(-.2,.2)), Side=Z^A;
            const V Heel=A*5+Side+Z*1.35;
            const double Reach=R(9.,14.);
            Limb({{A*1.6+Z*7,1.3},{Heel,1.55},{A*Reach-Z,1.12},
                  {A*(Reach+2)-Side*2-Z*R(5.,8.),.93}},true);
            if (I%2==0)
                Limb({{Heel,1.15},{A*6-Side*2-Z*3,1.02},{A*8-Side*3-Z*7,.94}},true);
        }
        Bough({0,1,24},{12,3,36},1.29,{6,5,4.4});
        Bough({0,1,30},{-13,-3,43},1.38,{6,6,5});
        Bough({-1,1,36},{-5,10,49},1.27,{7,6,6});
        Bough({-1,1,40},{10,-6,53},1.32,{6,7,5});
        Bough({-2,0,45},{-14,4,59},1.31,{6,6,6});
        Bough({-3,0,49},{-5,-9,63},1.26,{7,5,6});
        Bough({-2,-1,55},{6,5,68},1.24,{6,6,6});
        Bough({-2,-1,62},{-11,-2,74},1.18,{6,6,6});
        Bough({-3,0,68},{-3,4,78},1.15,{5,5,5});
        Bough({-5,0,75},{-7,1,84},1.12,{5,5,6});
    }

    // The low fork grows into two unequal leaders. Each bough starts on
    // its own stem so that the opening between them stays clear.
    void AncientSkeleton()
    {
        Limb({{{0,0,0},8.1},{{-1,0,12},6.6},{{1,0,26},5.8},
              {{-5,1,40},4.75},{{-10,2,58},3.9},{{-10,0,76},3.25},
              {{-15,-2,94},2.65},{{-13,1,113},2.15},{{-9,3,130},1.57},{{-12,2,143},.96}});
        Limb({{{1,0,22},5.1},{{9,-1,36},4.3},{{16,-3,49},3.84},
              {{18,-3,67},3.2},{{22,0,85},2.62},{{20,2,103},2.01},
              {{23,1,117},1.48},{{21,1,128},.96}});
        Limb({{{0,0,0},7.8},{{-1,1,-6},5.2},{{2,0,-13},2.66},{{-2,1,-20},.97}},true);
        for (int32 I=0; I<10; ++I)
        {
            const V A=Rad(.17+Tau*I/10+R(-.12,.12)), Side=(Z^A)*(I%2 ? 1. : -1.);
            const double Reach=R(21.,30.);
            const V Knee=A*10+Side*1.5+Z*2.7, Fork=A*(Reach*.72)+Side*3+Z*.36;
            Limb({{A*3+Z*R(11.,19.),2.6},{A*6+Z*6,3.35},{Knee,2.77},{Fork,1.8},
                  {A*Reach-Z*3,1.48},{A*(Reach+3)+Side-Z*R(10.,15.),.96}},true);
            Limb({{Knee,2.2},{A*12-Side*3-Z*4,1.6},{A*15-Side*5-Z*R(11.,16.),.94}},true);
            if (I%3!=1)
                Limb({{Fork,1.5},{Fork+Side*6+A*3-Z*3,1.12},{Fork+Side*8+A*6-Z*9,.96}},true);
        }
        Bough({-6,1,43},{-33,-6,60},2.29,{10,9,6});
        Bough({16,-3,50},{38,6,66},2.14,{10,9,7});
        Bough({-9,2,53},{-21,20,73},2.14,{12,10,8});
        Bough({17,-3,58},{23,-21,77},2.15,{11,10,8});
        Bough({-10,1,62},{-37,4,83},2.31,{12,11,8});
        Bough({-10,1,67},{-17,-21,86},2.05,{11,10,8});
        Bough({18,-3,68},{41,-5,89},2.08,{12,10,8});
        Bough({19,-2,73},{18,19,96},2.04,{11,10,8});
        Bough({-11,0,79},{-7,18,101},2.1,{12,10,8});
        Bough({-13,-1,86},{-32,-10,105},1.97,{12,11,9});
        Bough({22,0,86},{34,11,108},1.85,{10,10,8});
        Bough({21,1,91},{12,-15,111},1.82,{11,10,8});
        Bough({-15,-2,94},{-6,-13,115},1.81,{12,11,8});
        Bough({-14,-1,99},{-25,13,121},1.71,{11,10,9});
        Bough({21,2,104},{30,-5,121},1.51,{9,9,7});
        Bough({22,1,111},{20,3,128},1.48,{10,9,8});
        Bough({-13,1,113},{3,8,131},1.59,{10,9,8});
        Bough({-12,2,119},{-21,-4,134},1.44,{9,9,8});
        Bough({-9,3,129},{-12,2,143},1.25,{9,8,8});
    }

    void Skeleton()
    {
        if (Form==ECanopyBirchForm::Young) return YoungSkeleton();
        if (Form==ECanopyBirchForm::Ancient) return AncientSkeleton();
        Roots();
        Limb({{{0,0,0},5.5},{{-.8,0,9},4.3},{{1,.2,28},3.64},{{1.5,1,42},3.22},
              {{-.7,0,58},2.89},{{-2,.4,74},2.41},{{.8,1,89},1.96},
              {{3,.5,103},1.58},{{1,0,116},1.18},{{3,1,124},.96}});
        Bough({1,1,37},{-20,-4,52},1.73,{8,7,5.5});
        Bough({1,1,42},{17,9,59},1.64,{8,7,6});
        Bough({1,1,45},{9,-14,61},1.53,{7,8,6});
        Bough({0,0,51},{-12,16,69},1.85,{10,9,7});
        Bough({0,0,55},{-22,-7,74},1.76,{9,8,7});
        Bough({-1,0,57},{22,-3,76},1.93,{9,9,7});
        Bough({-2,0,63},{-5,-17,80},1.65,{10,8,7});
        Bough({-2,0,68},{12,15,86},1.57,{9,8,8});
        Bough({-2,0,72},{-17,7,91},1.62,{10,9,7});
        Bough({-1,1,77},{16,-10,94},1.59,{9,8,8});
        Bough({0,1,81},{-11,-9,99},1.46,{8,9,7});
        Bough({1,1,87},{-5,10,104},1.39,{9,7,8});
        Bough({2,1,91},{14,4,109},1.32,{7,8,7});
        Bough({3,0,97},{3,-9,113},1.26,{8,7,7});
        Bough({2,0,101},{-7,1,116},1.24,{7,7,7});
        Bough({1,0,110},{4,2,124},1.18,{7,7,8});
    }

    // Quarter-voxel coordinates continue across neighbouring faces. Offset
    // courses of lenticels keep the black marks short and horizontal.
    C Paper(int32 U, int32 H, int32 Salt) const
    {
        const uint32 Chip=Fleck(U/3,H/2,Salt);
        const uint32 Grain=Fleck(U/2,H/11,Salt+51);
        const int32 Row=H/11;
        const int32 Along=U+int32(Fleck(Row,7,Salt)%21);
        const uint32 Mark=Fleck(Along/22,Row,Salt+13);
        const int32 Edge=FMath::Abs(Along%22-11);
        const int32 Band=H%11-2-int32(Mark%6);
        const int32 Half=2+int32((Mark>>4)%8);
        const float Shade=.80f+.038f*(Chip%5)+.025f*(Grain%6);
        int32 Weathering=int32(Grain%57);
        if (Form==ECanopyBirchForm::Ancient && H<1024+88)
        {
            // Stagger the tips of the dark streaks independently of the horizontal grain rows.
            Weathering=9+int32(Fleck(U/2,0,Salt+51)%46)+int32(Fleck(U,0,Salt)%17)+int32(Grain%14);
        }
        if (H<1024+Weathering+int32(Chip%11)-8)
            return Paint(Grain%4 ? 0x53463f : 0x2d2929)*(.64f+.12f*(Chip%7));
        if (Edge<=Half && (Band==0 || (Band==1 && Edge<Half-1 && Mark%3!=0)
            || (Band==-1 && Edge<Half-3 && Mark%5==0)))
            return Paint(Mark%4 ? 0x30292b : 0x695f59)*Shade;
        if (Edge<Half && Band==2) return Paint(0xb7afa4)*Shade;
        return Paint(Chip%11 ? 0xe2dfd4 : 0xcac9be)*Shade;
    }

    bool IsRootBark(const V& Center) const
    {
        if (Form!=ECanopyBirchForm::Ancient)
            return Center.Z<0 || (Center.Z<10 && Center.Size2D()>5);

        // Follow the flared roots, varying the height around the trunk.
        // Keep the same threshold on the risers and tops of each voxel.
        if (Center.Z<4) return true;
        if (Center.Z>=16) return false;
        const double Angle=FMath::Atan2(Center.Y,Center.X);
        const int32 Strip=FMath::FloorToInt((Angle/Tau+.5)*48);
        const double Flare=FMath::Max(0.,Center.Size2D()-7.);
        return Center.Z<4+int32(Fleck(Strip,0,73)%6)+Flare*1.5;
    }

    void Bark()
    {
        const FIntVector Dirs[]={{1,0,0},{-1,0,0},{0,1,0},{0,-1,0},{0,0,1},{0,0,-1}};
        for (const auto& Cell : Wood)
        {
            const FIntVector P=Cell.Key;
            const V Center(P);
            const bool Root=IsRootBark(Center);
            for (const auto& Dir : Dirs)
            {
                if (Wood.Contains(P+Dir)) continue;
                const V N(Dir), U=N.Z==0 ? Z^N : X, W=N^U;
                const V Mid=Center+N*.5;
                const int32 Salt=FMath::RoundToInt(Center|N)*31+(N.X!=0 ? 53 : 11);
                if (Root && P.Z>=-2 && N.Z>=0)
                {
                    // Coarse fissures carry the dark base out onto the roots.
                    const V Corner=Mid-(U+W)*.5;
                    for (int32 I=0; I<4; ++I)
                    for (int32 J=0; J<2; ++J)
                    {
                        const int32 Col=FMath::RoundToInt(Center|U)*4+I;
                        const int32 Row=FMath::RoundToInt(Center|W)*2+J;
                        const uint32 Groove=Fleck(Col,Row/5,Salt);
                        const float Light=.76f+.08f*(Fleck(Col,Row,Salt+41)%6);
                        Patch(Corner+U*((I+.5)*.25)+W*((J+.5)*.5),U*.125,W*.25,
                              Paint(Groove%5 ? 0x604e40 : 0x3e3531)*Light);
                    }
                    continue;
                }
                // Continue the trunk's paper bark all the way along each bough.
                if (Root || N.Z!=0)
                {
                    C Color=Root ? Paint(0x544238) : Paint(0xd2cbbc);
                    if (N.Z<0) Color*=.66f;
                    Patch(Mid,U*.5,W*.5,Color*float(R(.68,1.15)));
                    continue;
                }
                const int32 X0=FMath::RoundToInt(Center|U)*4+1024;
                const int32 H0=P.Z*4+1024;
                const V Corner=Mid-(U+Z)*.5;
                for (int32 J=0; J<4; ++J)
                {
                    int32 Start=0;
                    C Ink=Paper(X0,H0+J,Salt);
                    for (int32 I=1; I<=4; ++I)
                    {
                        const C Next=I<4 ? Paper(X0+I,H0+J,Salt) : C::Transparent;
                        if (Ink==Next) continue;
                        Patch(Corner+U*((Start+I)*.125)+Z*((J+.5)*.25),U*((I-Start)*.125),Z*.125,Ink);
                        Ink=Next;
                        Start=I;
                    }
                }
            }
        }
        SettleRoots();
    }

    void Foliage()
    {
        TArray<V> Tips;
        Crown(Paint(0x326837),Paint(0x72ad3e),Paint(0xb6d654),&Tips);
        // Finer hanging branchlets alternate pairs of leaves along a curved stem.
        for (V P : Tips)
        {
            if (P.Size2D()<9 || R()>.47) continue;
            const V Out=P.GetSafeNormal2D(), Side=Z^Out;
            const int32 Count=Form==ECanopyBirchForm::Young ? Dice.RandRange(3,7)
                : Form==ECanopyBirchForm::Ancient ? Dice.RandRange(5,14) : Dice.RandRange(4,11);
            const double Lean=R(-.48,.48);
            const C Green=FMath::Lerp(Paint(0x4d8c34),Paint(0x96bf43),float(R()));
            for (int32 I=0; I<Count; ++I)
            {
                const double T=double(I)/Count;
                const V Q=P+Out*(.82-T)+Side*(Lean+.21*FMath::Sin(double(I)))-Z*1.17;
                for (V Axis : {Side,Out})
                    Face(P-Axis*.066,P+Axis*.066,Q+Axis*.066,Q-Axis*.066,Paint(0x584d2b));
                for (double Sign : {-1.,1.})
                {
                    const V Ray=(Side*Sign+Out*R(-.62,.92)).GetSafeNormal();
                    const double Length=R(1.38,2.38)*(1.-T*.42)*LeafSize;
                    const V D=(Ray-Z*R(.45,1.25))*Length;
                    const V Across=Ray^Z;
                    Blade(Q,D,Across*(Length*.46),Across^D.GetSafeNormal(),Green*float(R(.77,1.18)));
                }
                P=Q;
            }
        }
    }
};
}

ACanopyBirch::ACanopyBirch()
{
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("RootCollar")));
#if WITH_EDITORONLY_DATA
    bRunConstructionScriptOnDrag=false;
#endif
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Mat(TEXT("/Game/CubeGame/Materials/M_CubeVertexColor.M_CubeVertexColor"));
    Surface=Mat.Object;
}

void ACanopyBirch::OnConstruction(const FTransform& Transform)
{
    Super::OnConstruction(Transform);
    Rebuild();
}

void ACanopyBirch::PostRegisterAllComponents()
{
    Super::PostRegisterAllComponents();
    if (HasAnyFlags(RF_WasLoaded) && !Mesh && !IsTemplate()) Rebuild();
}

void ACanopyBirch::Rebuild()
{
    if (!Surface || !GetWorld() || IsTemplate()) return;
    Canopy::PrepareMesh(this,Mesh);
    Birch::FCarver Tree(Seed,LeafScale,Form);
    Tree.Skeleton();
    Tree.Bark();
    Tree.Submit(Mesh,0,Surface);
    Tree.Dice.Initialize(Seed ^ 0x4381b);
    Tree.Foliage();
    Tree.Submit(Mesh,1,Surface);
}
