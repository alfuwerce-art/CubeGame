#include "CanopyOak.h"
#include "CanopyBuilder.h"
#include "UObject/ConstructorHelpers.h"

ACanopyOak::ACanopyOak()
{
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("RootCollar")));
#if WITH_EDITORONLY_DATA
    bRunConstructionScriptOnDrag = false;
#endif
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Mat(TEXT("/Game/CubeGame/Materials/M_CubeVertexColor.M_CubeVertexColor"));
    Surface = Mat.Object;
}

namespace Oak
{
using namespace Canopy;
struct FCarver : FCanopyBuilder
{
    const ECanopyOakForm Form;
    TArray<V> RootDirections;
    FCarver(int32 Seed, float InScale, ECanopyOakForm InForm)
        : FCanopyBuilder(Seed,InScale), Form(InForm) {}

    // Keep the original crossing, then turn the buried tips more steeply down.
    void RootTip(FKnot Bend, V Foot, double Width)
    {
        const V Direction=(Foot-Bend.Pos).GetSafeNormal2D();
        const V Crossing=FMath::Lerp(Bend.Pos,Foot,.80)*V(1,1,0);
        const double Run=FMath::Clamp(Foot.Size2D()*.194,3.8,10.5);
        const double Slope=.62+.17*Width;
        const V End=Crossing+(Direction-Z*Slope)*Run;
        const double Drop=Run*(1.15+.32*FMath::Sin(Foot.X+Foot.Y));
        const V Side=(Z^Direction)*FMath::Sin(Foot.Y);
        const V Turn=End+(Direction*.36+Side*.28-Z*.46)*Drop;
        const V Tip=End+(Direction*.48-Side*.12-Z)*Drop;
        Limb({Bend,{Crossing,Width*1.32},{End,Width*1.08},{Turn,.98},{Tip,.91}},true);
    }

    void Branch(double Base, V Elbow, V Bend, V Tip, double Width, V Extent)
    {
        V Start(0,0,Base);
        if (Form==ECanopyOakForm::Ancient && Base>62)
        {
            // Upper scaffolds originate on the nearer of the two leaders.
            const double T=FMath::Clamp((Base-62.)/28.,0.,1.);
            Start+=Elbow.X>10 ? V(18+5*T,-2,0) : V(1-15*T,2+3*T,0);
        }
        // A bough twists in plan and changes pitch on its way out of the
        // trunk. Vary the balance of the two bends with the reach of the arm.
        const V Out=(Tip-Start).GetSafeNormal2D();
        const V Side=(Z^Out)*(R()<.5 ? -1. : 1.);
        const double Reach=(Tip-Start).Size2D();
        const double Sweep=FMath::Min(Reach*.16,Width*1.36);
        const V Shoulder=Elbow+Side*Sweep*R(.52,1.)-Z*R(.52,1.12)*Sweep;
        const V Crook=Bend-Side*Sweep*R(.36,.88)+Z*R(.05,.46)*Sweep;
        const V Center=Tip+Z*3.1;
        const V Wrist=FMath::Lerp(Crook,Center,.54)+Side*(Sweep*.42)-Z*(Sweep*.39);
        const V Turn=FMath::Lerp(Shoulder,Crook,.44)+Side*(Sweep*.36)+Z*(Sweep*.30);
        Limb({{Start,Width*1.25},{Shoulder,Width*.93},{Turn,Width*.78},{Crook,Width*.58},
              {Wrist,Width*.40},{Center,FMath::Max(.95,Width*.24)}});

        // Split before entering the crown. Each tip ends inside its own
        // volume of leaves, including the shorter, lower lateral shoot.
        const V SideTip=Center+(Side*R(.48,.74)-Out*R(.24,.62))*Extent-Z*R(1.6,3.8);
        const V Split=FMath::Lerp(Turn,Crook,R(.08,.84));
        const V Hook=FMath::Lerp(Split,SideTip,.61)+Side*(Width*.42)+Z*(Width*.16);
        Limb({{Split,Width*.43},{Hook,FMath::Max(1.1,Width*.28)},{SideTip,.93}});
        Pads.Add({Center,Extent,SideTip});
    }
    // Narrow root plate, a single bent leader and progressively shorter
    // branches. The top bud is deliberately off the trunk centre line.
    void YoungSkeleton()
    {
        Limb({{{0,0,0},7.4},{{0,0,11},5.7},{{1,0,24},4.6},{{2,0,36},4.1},
              {{-1,1,46},3.6},{{-2,1,59},2.9},{{2,0,71},2.1},{{4,0,80},1.4}});
        for(int32 I=0;I<6;++I)
        {
            const V A=Rad(.35+Tau*I/6.+R(-.15,.15));
            RootDirections.Add(A);
            const V Side=Z^A;
            const double L=R(14,21);
            const FKnot Bend{A*(L*.72)+Side*1.6+Z*1.65,1.42};
            Limb({{A*3+Z*R(12,21),1.6},{A*5.7+Z*7,2.1},{A*9+Z*2.7,1.9},Bend});
            RootTip(Bend,A*L+Side,.94);
            if (I%2) RootTip({A*9+Z*2.7,1.42},A*(L*.76)-Side*3.1,.83);
        }
        Branch(25,{6,-1,30},{10,-4,34},{15,-5,37},1.96,{9,8,5});
        Branch(30,{-5,3,36},{-12,5,39},{-17,6,46},2.12,{11,10,6});
        Branch(36,{2,7,43},{6,12,47},{8,14,52},2.35,{11,10,6});
        Branch(40,{-3,-5,46},{-6,-10,50},{-7,-11,53},2.03,{11,9,6.6});
        Branch(45,{6,0,50},{11,0,55},{15,1,61},2.28,{11,10,6});
        Branch(51,{-7,2,57},{-9,3,60},{-12,3,65},2.14,{11,10,7});
        Branch(58,{-1,-5,62},{2,-7,65},{3,-8,68},1.95,{10,9,6});
        Branch(61,{1,4,67},{2,7,71},{3,8,73},1.85,{10,9,6.6});
        Branch(66,{2,0,70},{3,0,76},{4,0,80},1.82,{10,9,6.8});
    }

    // A low fork, long lateral scaffolds and an interrupted double crown.
    // The trunk flares asymmetrically into wide, forked roots.
    void AncientSkeleton()
    {
        Limb({{{0,0,0},21.8},{{-1,0,14},19.3},{{-2,1,28},17.4},
              {{0,1,39},16.6},{{3,1,50},14.8},{{1,2,62},11.7},
              {{-5,3,74},9.2},{{-13,5,86},7.1},{{-14,6,98},5.8},{{-21,6,108},3.6}});
        Limb({{{0,0,37},12.4},{{9,-1,53},11.6},{{19,-2,64},9.4},
              {{25,-2,79},8.1},{{22,0,90},6.6},{{29,1,103},4.8}});
        for(int32 I=0;I<10;++I)
        {
            const V A=Rad(.16+Tau*I/10.+R(-.12,.12)), Side=(Z^A)*(I%2 ? 1. : -1.);
            RootDirections.Add(A);
            const double L=R(42,56);
            const V Knee=A*21+Side*1.7+Z*R(9,15), Heel=A*30+Side*3.+Z*4.;
            const FKnot Main{A*(L*.80)+Z*2.9,2.67}, Fork{A*(L*.74)+Side*8.+Z*2.25,2.24};
            Limb({{A*13+Z*R(31,49),3.7},{A*16+Z*22,4.35},{Knee,5.6},{Heel,4.36},Main});
            Limb({{Heel,3.55},Fork});
            RootTip(Main,A*L-Side*2,1.37);
            RootTip(Fork,A*(L*.9)+Side*11.,1.16);
        }
        Branch(28,{-21,-2,38},{-34,-4,41},{-52,-5,46},5.3,{18,15,7});
        Branch(31,{20,5,43},{33,9,46},{49,11,52},5.9,{19,16,8});
        Branch(40,{-16,15,48},{-28,27,56},{-42,31,61},6.1,{19,16,8});
        Branch(42,{2,-17,50},{7,-29,52},{6,-39,58},5.45,{18,15,8});
        Branch(45,{20,-8,57},{36,-17,58},{51,-24,67},6.2,{23,17,9});
        Branch(48,{-19,-8,59},{-35,-14,62},{-47,-23,70},6.75,{23,18,10});
        Branch(51,{5,20,61},{8,31,67},{15,42,72},5.7,{22,17,9});
        Branch(57,{-23,2,69},{-44,5,73},{-59,7,81},6.55,{20,18,9});
        Branch(59,{-6,-17,68},{-15,-22,73},{-20,-31,79},5.4,{17,16,9});
        Branch(62,{20,13,72},{38,21,79},{46,22,84},6.5,{23,20,10});
        Branch(64,{25,-4,74},{44,-9,80},{56,-9,88},5.5,{18,15,9});
        Branch(69,{-17,16,77},{-28,24,85},{-31,28,92},5.8,{24,19,10});
        Branch(75,{6,-9,81},{17,-19,84},{23,-25,92},5.9,{21,18,9});
        Branch(78,{-19,0,87},{-33,-7,92},{-41,-10,98},6.7,{22,19,10});
        Branch(83,{1,12,93},{7,20,100},{11,22,105},5.8,{21,18,10});
        Branch(86,{-11,-9,95},{-13,-15,99},{-10,-20,104},5.5,{20,17,9});
        Branch(89,{19,-2,95},{26,1,101},{32,3,107},5.9,{21,16,10});
        Branch(91,{-15,3,102},{-17,3,108},{-21,6,115},5.4,{22,19,10});
        Branch(95,{-6,-1,103},{3,0,111},{6,-3,116},4.7,{18,17,9});
    }

    void Skeleton()
    {
        if (Form==ECanopyOakForm::Young) return YoungSkeleton();
        if (Form==ECanopyOakForm::Ancient) return AncientSkeleton();
        Limb({{{0,0,0},14},{{-.8,.2,10},12},{{.4,.4,26},10.4},
              {{0,0,40},10.9},{{-1,1,52},9.8},{{-.6,1,64},8.1},
              {{-4,2,76},6.4},{{-1,2,88},5.1},{{-2,3,102},3.6},{{-5,3,111},2.4}});
        for(int32 I=0; I<10; ++I)
        {
            V A=Rad(.27+I*Tau/10+R(-.13,.13)), B=Z^A;
            RootDirections.Add(A);
            const double Len=R(21,24);
            V Knee=A*R(11,14)+Z*R(8,13);
            V Foot=A*(Len*.79)+B*R(-1.6,1.6)+Z*2.7;
            Limb({{A*8.6+Z*R(18,30),3.15},{Knee,4.1},{Foot,3.52},{A*Len+B*R(-2,2)+Z*.4,2.05}});
            // Broad buttresses climb into the shaft. Stagger the tops so
            // that they join the primary boughs at different heights.
            Limb({{Knee,3.35},{A*10.8+Z*22,2.7},{A*9.7+Z*R(34,46),2.21}});
        }
        // Low side boughs, lifted main arms, rear canopy and stepped leader.
        Branch(37,{10,3,41},{20,3,44},{28,4,45},2.45,{10,9,5});
        Branch(40,{-12,-2,46},{-22,-4,48},{-33,-5,53},3.34,{14,11,6.6});
        Branch(44,{-12,9,49},{-27,14,54},{-38,16,60},3.6,{13,10,6.4});
        Branch(44,{10,-7,54},{19,-11,57},{22,-15,68},4.85,{18,15,9});
        Branch(50,{15,2,56},{29,0,60},{41,1,60},3.5,{13,11,7});
        Branch(50,{3,13,57},{6,26,60},{7,34,65},4.6,{16,14,8});
        Branch(59,{-12,0,69},{-26,-1,73},{-30,-2,82},4.48,{20,16,9});
        Branch(64,{-14,-9,70},{-25,-18,71},{-39,-19,76},3.0,{12,10,7});
        Branch(61,{11,13,72},{24,17,75},{32,16,82},4.6,{17,14,8});
        Branch(64,{-8,16,73},{-14,22,78},{-21,27,85},4.1,{15,13,9});
        Branch(67,{-4,-12,71},{-5,-19,74},{-7,-20,75},2.2,{9,8,5});
        Branch(75,{7,1,81},{16,3,89},{22,4,96},3.6,{12,12,8});
        Branch(78,{2,-7,86},{6,-14,90},{3,-13,94},3.9,{16,13,8});
        Branch(84,{-9,7,92},{-16,9,97},{-19,10,102},3.7,{14,12,7});
        Branch(89,{-1,6,97},{2,15,100},{5,19,104},3.1,{14,11,7});
        Branch(95,{-2,2,101},{-4,2,107},{-5,3,111},3.2,{12,11,7});
    }

    // Quantise the base on a coarser lattice than the twigs. Re-union
    // columns rather than stacking individual planks on top of the trunk.
    void Flares()
    {
        // The two alternate silhouettes already include their buttresses.
        if (Form!=ECanopyOakForm::Mature) return;
        TMap<FIntVector, uint8> Coarse;
        for (auto It=Wood.CreateIterator();It;++It)
        {
            FIntVector P=It.Key();
            if (P.Z>=40) continue;
            const int32 Size=P.Z<16 ? 3 : 2;
            auto Snap=[Size](int32 T){return FMath::FloorToInt(double(T)/Size)*Size;};
            FIntVector Origin(Snap(P.X),Snap(P.Y),Snap(P.Z));
            if (P.X==Origin.X+1 && P.Y==Origin.Y+1 && P.Z==Origin.Z+1)
                Coarse.Add(Origin,Size);
            It.RemoveCurrent();
        }
        // Keep the 3 dm and 2 dm grids joined at the shoulder of the roots.
        for (const auto& Cell: Coarse)
        {
            const int32 Size=Cell.Value;
            for (int32 I=0;I<Size;++I)
            for (int32 J=0;J<Size;++J)
            for (int32 K=0;K<Size;++K)
            {
                auto Q=Cell.Key+FIntVector(I,J,K);
                Wood.Add(Q,2);
                if(Q.Z==16) Wood.Add(Q-FIntVector(0,0,1),2);
            }
        }
        // Narrower natural folds breaking up the broad coarse planes.
        for(int32 I=0;I<11;++I)
        {
            const V D=Rad(.15+I*Tau/11.);
            const V Side=Z^D;
            Limb({{D*14+Z*9,2.2},{D*12.2+Z*18,1.85},
                  {D*11.4+Side*.8+Z*(30+I%4),1.55},{D*10.7+Z*(37+I%5*2),1.37}});
        }

        // Stagger the short transition from the 3 dm root grid to the
        // 2 dm trunk grid. Only extend supported steps above the collar.
        TArray<FIntVector> Shoulders;
        const FIntVector Up(0,0,1);
        for (const auto& Cell : Wood)
        {
            const FIntVector P=Cell.Key;
            if (P.Z!=14 || Wood.Contains(P+Up)) continue;
            const int32 Rise=1+int32(Fleck((P.X+64)/2,(P.Y+64)/2,137)%4);
            const FIntVector Top=P+Up*Rise;
            if (Wood.Contains(Top+FIntVector(1,0,0)) || Wood.Contains(Top-FIntVector(1,0,0))
                || Wood.Contains(Top+FIntVector(0,1,0)) || Wood.Contains(Top-FIntVector(0,1,0)))
            {
                for (int32 H=1;H<=Rise;++H) Shoulders.Add(P+Up*H);
            }
        }
        for (const auto& P : Shoulders) Wood.Add(P,2);
    }

    void MatureRootEnds()
    {
        constexpr double Lengths[] = {39,32,36,31,37,35,39,34,41,33};
        for(int32 I=0;I<RootDirections.Num();++I)
        {
            const V A=RootDirections[I], B=(Z^A)*(I%2 ? 1. : -1.);
            const double L=Lengths[I];
            const V Shoulder=A*16+Z*4.4;
            const V Elbow=A*23+B*1.6+Z*3.35;
            const FKnot Split{A*(L*.80)+B*3.+Z*2.15,1.98};
            Limb({{Shoulder,3.35},{Elbow,2.94},Split});
            RootTip(Split,A*L+B*.8,1.05);
            if(I%3!=1)
            {
                const FKnot Fork{A*(L*.75)-B*3.+Z*1.7,1.54};
                Limb({{Elbow,2.1},Fork});
                RootTip(Fork,A*(L*.88)-B*6.,.94);
            }
        }
    }

    // Branch below the collar along the same axes as the exposed buttresses.
    // Dimensions are in dm. Keep these paths out of the vertical gap fill.
    void DeepRoots()
    {
        const bool Young=Form==ECanopyOakForm::Young;
        const bool Ancient=Form==ECanopyOakForm::Ancient;
        const double Radius=Young ? 6. : Ancient ? 17. : 11.;
        const double Depth=Young ? 16. : Ancient ? 31. : 24.;
        const V Drift=RootDirections[0]*Depth;
        const V Split=Drift*.12-Z*(Depth*.53);
        Limb({{V::ZeroVector,Radius},{Split,Radius*.32},
              {-Drift*.06-Z*(Depth*.79),Radius*.18},{Drift*.03-Z*Depth,.95}},true);
        Limb({{Split,Radius*.23},{Drift*.36-Z*(Depth*.68),1.25},
              {Drift*.43-Z*(Depth*.88),.91}},true);

        for(int32 I=0;I<RootDirections.Num();++I)
        {
            const V A=RootDirections[I], Side=(Z^A)*(I%2 ? 1. : -1.);
            const double Drop=Depth*R(.50,.89);
            const V Knee=A*(Radius*1.18)+Side*(Drop*.14)-Z*(Drop*.39);
            const V End=Knee+A*(Drop*.34)-Side*(Drop*.16)-Z*(Drop*.61);
            Limb({{A*(Radius*.76)-Z,Radius*.34},{Knee,Radius*.19},
                  {Knee+A*(Drop*.29)-Z*(Drop*.26),1.15},{End,.91}},true);
            if (I%2==0)
                Limb({{Knee,1.12},{Knee+(A*.12+Side*.41-Z*.34)*Drop,.91}},true);
        }
    }

    void RootEnds()
    {
        // The mature oak's outer roots join the coarse root collar after Flares.
        if (Form==ECanopyOakForm::Mature) MatureRootEnds();
        TMap<FIntPoint, int32> Floor;
        for (const auto& Cell : Wood)
        {
            FIntVector P=Cell.Key;
            if (P.Z>5) continue;
            int32& Bottom=Floor.FindOrAdd(FIntPoint(P.X,P.Y),6);
            Bottom=FMath::Min(Bottom,P.Z);
        }
        for (const auto& Col : Floor)
        {
            const FIntPoint P=Col.Key;
            // Close the collar but leave the diagonal ends free of vertical fill.
            const int32 Depth=P.SizeSquared()<169 ? 2 : 1;
            for (int32 H=Col.Value-1;H>=-Depth;--H)
                Wood.Add(FIntVector(P.X,P.Y,H),2);
        }
        DeepRoots();
    }

    // One contiguous face, painted using hard-edged vertex colours. Collapse
    // identical pixels into spans so that long streaks cost a single quad.
    void Grain(V Corner,V U,V W,double Width,double Height,C Base,int32 Salt,double Rate)
    {
        const int32 NX=FMath::Max(1,FMath::RoundToInt(Width*Rate));
        const int32 NY=FMath::Max(1,FMath::RoundToInt(Height*Rate));
        const V DU=U*(Width/NX), DW=W*(Height/NY);
        constexpr float Shades[]={.48f,.64f,.77f,.90f,1.f,1.14f,1.29f,1.51f,1.74f};
        for(int32 I=0;I<NX;++I)
        {
            int32 Start=0, Last=-1;
            const int32 Phase=Fleck(I/2,11,Salt)%11;
            for(int32 J=0;J<=NY;++J)
            {
                int32 Shade=-1;
                if(J<NY)
                {
                    uint32 Streak=Fleck(I/3,(J+Phase)/10,Salt);
                    uint32 Chip=Fleck(I/2,(J+Phase)/3,Salt+43);
                    uint32 Dot=Fleck(I,J,Salt+73);
                    Shade=3+int32(Streak%3);
                    if((Streak>>4)%7==0) --Shade;
                    if(Chip%5==1) ++Shade;
                    if(Chip%5==2) --Shade;
                    if(Dot%21==0) Shade+=2;
                    if(Dot%26==0) Shade-=2;
                    if(I==0 && Streak%3==0) --Shade;
                    if((I==NX-1 && Chip%3==0) || (J==NY-1 && Chip%2==1)) ++Shade;
                    Shade=FMath::Clamp(Shade,0,8);
                }
                if(Shade==Last) continue;
                if(Last>=0)
                {
                    V P=Corner+DU*I+DW*Start, H=DW*(J-Start);
                    Face(P,P+DU,P+DU+H,P+H,Base*Shades[Last]);
                }
                Start=J; Last=Shade;
            }
        }
    }

    // Raised shoulders finish at the perimeter of the underlying surface.
    // No dark rectangular seam or backing plane between adjoining faces.
    void Ridge(V P,V U,V W,double A,double B,double Depth,C Brown,int32 Salt,double Rate)
    {
        V N=U^W;
        V Top=P+N*Depth;
        const double Lip=FMath::Min(.092,Depth*.62);
        const double XH=A-Lip, YH=B-Lip;
        Grain(Top-U*XH-W*YH,U,W,2*XH,2*YH,Brown,Salt,Rate);
        if(Depth<.001) return;
        for(double K : {-1.,1.})
        {
            V S=K*U,T=K*W;
            Face(P+S*A-T*B,P+S*A+T*B,Top+S*XH+T*YH,Top+S*XH-T*YH,Brown*.90f,1.56);
            Face(P+T*B+S*A,P+T*B-S*A,Top+T*YH-S*XH,Top+T*YH+S*XH,Brown*.92f,1.50);
        }
    }

    // A clipped square branch scar, including a stepped end-grain spiral.
    void Knot(V Axis,V Out,double Radius,double Rise)
    {
        const V U=Z^Out;
        // Sample the whole scar, not just its centre. A taller neighbour
        // must never cut through the exposed face of a branch stump.
        int32 Wall=0;
        const int32 Edge=FMath::CeilToInt(Radius-.5);
        for(int32 J=-Edge;J<=Edge;++J)
        for(int32 H=-Edge;H<=Edge;++H)
        for(int32 I=0;I<22;++I)
            if(Wood.Contains(FIntVector(Axis+U*J+Z*H+Out*I)))
                Wall=FMath::Max(Wall,I);
        const V P=Axis+Out*(Wall+.50+Rise);
        const C Cb=Paint(0x885034);
        for(double K : {-1.,1.})
        {
            V Side=U*K;
            V Up=Z*K;
            const double Reach=Rise+7.;
            const V Back=P-Out*(Reach*.5);
            Grain(Back+Side*Radius-Up*Radius-Out*(Reach*.5),Up,Out,2*Radius,Reach,Cb*.84f,Wall+71,4);
            Grain(Back+Up*Radius+Side*Radius-Out*(Reach*.5),-Side,Out,2*Radius,Reach,Cb*.89f,Wall+61,4);
        }
        Ridge(P,U,Z,Radius,Radius,.14,Cb*1.07f,Wall+7,5);
        // Square growth rings with an open, curling centre.
        const V Cap=P+Out*.14;
        const double Q=(Radius-.11)/13.;
        const FIntPoint Corners[]={{-10,-11},{-10,10},{10,10},{10,-9},{-5,-9},{-5,5},{5,5},{5,-4},{0,-4},{0,0}};
        for(int32 I=1;I<int32(UE_ARRAY_COUNT(Corners));++I)
        {
            FIntPoint A=Corners[I-1], B=Corners[I];
            const V Mid=Cap+(U*(A.X+B.X)+Z*(A.Y+B.Y))*(Q*.5);
            const double DX=FMath::Abs(B.X-A.X)*Q*.5,DZ=FMath::Abs(B.Y-A.Y)*Q*.5;
            Ridge(Mid,U,Z,DX+Q*.93,DZ+Q*.93,.039+.002*I,Cb*.59f,Wall+I,5);
        }
    }

    // The trunk uses one relief field per exposed plane. Adjacent voxels
    // sample identical edge positions even across the root collar at z=14.5.
    // Only the actual perimeter of a patch returns to the wood surface.
    void TrunkBark(const TSet<FIntVector>& Cells, V N)
    {
        const V U=Z^N;
        const FIntVector Side(U), Up(0,0,1);
        constexpr int32 Columns=4, Rows=2;
        const C Umber=Paint(0x885537);
        for (const FIntVector& P : Cells)
        {
            const V Corner=V(P)+(N-U-Z)*.5;
            const int32 X0=FMath::RoundToInt(V(P)|U)*Columns;
            const int32 Y0=P.Z*Rows;
            const int32 Salt=FMath::RoundToInt(V(P)|N)*37 + (N.X!=0 ? 13 : 71);
            V Grid[Rows+1][Columns+1];
            for(int32 J=0; J<=Rows; ++J)
            for(int32 I=0; I<=Columns; ++I)
            {
                const int32 DX=(I==Columns)-(I==0), DY=(J==Rows)-(J==0);
                const bool Rim=(DX && !Cells.Contains(P+Side*DX))
                    || (DY && !Cells.Contains(P+Up*DY))
                    || (DX && DY && !Cells.Contains(P+Side*DX+Up*DY));
                const double T=double(X0+I)/Columns, H=double(Y0+J)/Rows;
                const double Drift=T+.23*FMath::Sin(.39*H+.65*T+Salt);
                const double Fold=.5+.5*FMath::Sin(3.1*Drift+.63*FMath::Sin(1.7*Drift+Salt));
                const double Depth=Rim ? 0. : .044+.089*Fold+.017*FMath::Sin(6.7*Drift+.27*H);
                Grid[J][I]=Corner+U*(double(I)/Columns)+Z*(double(J)/Rows)+N*Depth;
            }
            for(int32 I=0; I<Columns; ++I)
            for(int32 J=0; J<Rows; ++J)
            {
                const int32 Col=X0+I+1024, Row=(Y0+J)*2+1024;
                const int32 Phase=Fleck(Col/2,11,Salt)%17;
                const uint32 Streak=Fleck(Col/2,(Row+Phase)/18,Salt);
                const uint32 Chip=Fleck(Col,(Row+Phase)/4,Salt+43);
                const uint32 Dot=Fleck(Col,Row,Salt+73);
                float Value=.78f+.074f*(Streak%7)+.036f*(Chip%5);
                if (Chip%13==0) Value*=.76f;
                if (Dot%19==0) Value*=1.32f;
                if (Dot%29==0) Value*=.69f;
                Face(Grid[J][I],Grid[J][I+1],Grid[J+1][I+1],Grid[J+1][I],Umber*Value);
            }
        }
    }

    void Bark()
    {
        const FIntVector Axes[]={{1,0,0},{0,1,0},{0,0,1}};
        for(int32 Axis=0;Axis<3;++Axis)
        for(int32 Sign : {-1,1})
        {
            const FIntVector Out=Axes[Axis]*Sign;
            TSet<FIntVector> Used, Trunk;
            for(const auto& Cell : Wood)
            {
                const FIntVector P=Cell.Key;
                if(Wood.Contains(P+Out) || Used.Contains(P)) continue;
                int32 G=(Cell.Value==Axis) ? (Axis+2)%3 : Cell.Value;
                if(P.Z<42) G=Axis==2 ? (FMath::Abs(P.X)>FMath::Abs(P.Y)?0:1) : 2;
                const V N(Out), W(Axes[G]), U=W^N;
                const FIntVector Step(W), Cross(U);
                auto Free=[&](FIntVector T)
                {
                    return (P.Z<15)==(T.Z<15) && Wood.Contains(T)
                        && !Wood.Contains(T+Out) && !Used.Contains(T);
                };
                const int32 Limit=P.Z<42 ? 20 : 10;
                int32 Lo=0,Hi=0;
                while(Hi-Lo+1<Limit && Free(P+Step*(Lo-1))) --Lo;
                while(Hi-Lo+1<Limit && Free(P+Step*(Hi+1))) ++Hi;
                auto Full=[&](int32 Side)
                {
                    for(int32 I=Lo;I<=Hi;++I)
                        if(!Free(P+Step*I+Cross*Side)) return false;
                    return true;
                };
                int32 Left=0,Right=0;
                const int32 Span=Axis==2 ? 5 : 3;
                while(Right-Left+1<Span && Full(Left-1)) --Left;
                while(Right-Left+1<Span && Full(Right+1)) ++Right;
                for(int32 I=Lo;I<=Hi;++I)
                for(int32 J=Left;J<=Right;++J) Used.Add(P+Step*I+Cross*J);

                const V Mid=V(P)+N*.5+W*((Hi+Lo)*.5)+U*((Left+Right)*.5);
                const double A=(Right-Left+1)*.5,B=(Hi-Lo+1)*.5;
                const int32 Salt=Dice.RandRange(10,100000);
                C Brown=FMath::Lerp(Paint(0x59362a),Paint(0xa86a42),float(R(.08,.92)));
                if(Mid.Z<.1 && N.Z<0) Brown*=.78f;
                if(N.Z<0) Brown*=.68f;
                const double Depth=Axis==2 || B<1. ? 0. : R(.045,.195);
                const double Rate=Mid.Z<-2 || (Mid.Z<0 && N.Z<0) ? 1 : Mid.Z<46 ? 4 : Mid.Z<74 ? 2 : 1;
                // Keep the existing random stream for all other surfaces.
                // Include strips reaching the collar from below, so relief
                // continues through the join without a horizontal bevel.
                if (G==2 && P.Z<54 && P.Z+Hi>=14)
                {
                    for(int32 I=Lo;I<=Hi;++I)
                    for(int32 J=Left;J<=Right;++J) Trunk.Add(P+Step*I+Cross*J);
                }
                else Ridge(Mid,U,W,A,B,Depth,Brown,Salt,Rate);
            }
            if (!Trunk.IsEmpty()) TrunkBark(Trunk,V(Out));
        }
        if (Form==ECanopyOakForm::Young)
        {
            Knot(V(1,0,19),-Y,1.19,.48);
            Knot(V(0,-1,31),X,.94,.46);
            return;
        }
        if (Form==ECanopyOakForm::Ancient)
        {
            Knot(V(-7,0,25),-Y,2.92,1.27);
            Knot(V(8,0,37),-Y,1.74,1.);
            Knot(V(0,-4,21),X,2.15,.84);
            Knot(V(-6,0,32),Y,2.35,1.1);
            Knot(V(0,6,23),-X,1.93,.84);
            return;
        }
        Knot(V(-4,0,28),-Y,2.14,.86);
        Knot(V(6,0,17),-Y,1.60,.79);
        Knot(V(0,3,33),X,1.77,.62);
        Knot(V(2,0,23),Y,1.84,.93);
        Knot(V(0,-2,18),-X,1.51,.74);
    }

    void Vines()
    {
        for(int32 Id: {1,3,4,6,8,12,13})
        {
            if (!Pads.IsValidIndex(Id)) continue;
            const auto& Pad=Pads[Id];
            for(int32 J=0; J<3; ++J)
            {
                double T=-1.42+R(-.64,.64);
                V P=Pad.Center+Rad(T)*Pad.Size*.78;
                int32 Count=Dice.RandRange(9,24);
                for(int32 I=0;I<Count;++I)
                {
                    V Q=P+V(.18*FMath::Sin(I*.45+T),I<4?-1.:.09,-1.23);
                    Face(P-X*.12,P+X*.12,Q+X*.12,Q-X*.12,Paint(0x486124));
                    double K=I%2?1.:-1.;
                    V D=V(K*R(.68,1.3),-.3,-1.3)*(1.-.33*I/Count);
                    Blade(P,D,V(-D.Z,0,D.X)*.43,-Y,Paint(0x91c033)*float(R(.62,1.25)));
                    P=Q;
                }
            }
        }
    }

};
}

void ACanopyOak::OnConstruction(const FTransform& Transform)
{
    Super::OnConstruction(Transform);
    Rebuild();
}

void ACanopyOak::PostRegisterAllComponents()
{
    Super::PostRegisterAllComponents();
    if (HasAnyFlags(RF_WasLoaded) && !Mesh && !IsTemplate()) Rebuild();
}

void ACanopyOak::Rebuild()
{
    if (!Surface || !GetWorld() || IsTemplate()) return;
    Canopy::PrepareMesh(this,Mesh);
    Oak::FCarver Tree(Seed,LeafScale,Form);
    Tree.Skeleton();
    Tree.Flares();
    Tree.RootEnds();
    Tree.Bark();
    Tree.SettleRoots();
    Tree.Submit(Mesh,0,Surface);
    // Keep leaf placement independent of the random draws used by bark.
    Tree.Dice.Initialize(Seed ^ 817 ^ 541548832);
    Tree.Crown(Oak::Paint(0x28552b),Oak::Paint(0x53942f),Oak::Paint(0x91bd39));
    Tree.Submit(Mesh,1,Surface);
    if (bTrailingVines) { Tree.Vines(); Tree.Submit(Mesh,2,Surface); }
}
