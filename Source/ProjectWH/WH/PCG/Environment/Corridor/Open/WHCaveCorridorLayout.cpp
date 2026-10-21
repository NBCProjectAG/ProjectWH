#include "WHCaveCorridorLayout.h"
#include "Engine/StaticMesh.h"
#include "Algo/Reverse.h"
namespace
{
    FVector Bezier(const TArray<FVector>& Points, float T)
    {
        TArray<FVector> Work=Points;
        for(int32 N=Work.Num()-1;N>0;--N) for(int32 I=0;I<N;++I) Work[I]=FMath::Lerp(Work[I],Work[I+1],T);
        return Work[0];
    }
    struct FCandidate { FVector Center; float Radius; float Noise; };

    bool FindRockRoutes(FWHCaveCorridorStateStruct& S,float Lead)
    {
        const float Clearance=S.PassageWidth*0.5f+30.f;
        const float Margin=Clearance+5.f;
        const auto Position=[&](int32 At) { FVector P=WHCaveCorridor::CellCenter(S,At%S.Columns,At/S.Columns); P.Z=0; return P; };
        TBitArray<> Free(false,S.Columns*S.Rows);
        for(int32 At=0;At<Free.Num();++At)
        {
            const FVector P=Position(At);
            bool bFree=P.X>Margin+100.f&&P.X<S.Depth-Margin-100.f&&FMath::Abs(P.Y)<S.Width*0.5f-Margin-100.f;
            for(const auto& Rock:S.Rocks)
            {
                const FVector V=FRotator(0,-Rock.Yaw,0).Quaternion().RotateVector(P-Rock.Center);
                const double DX=FMath::Max(0.0,FMath::Abs(V.X)-Rock.HalfFootprint.X),DY=FMath::Max(0.0,FMath::Abs(V.Y)-Rock.HalfFootprint.Y);
                bFree&=DX*DX+DY*DY>=Margin*Margin;
            }
            Free[At]=bFree;
        }
        const auto Nearest=[&](const FVector& P)
        {
            int32 Best=INDEX_NONE; double Distance=400.f*400.f;
            for(int32 At=0;At<Free.Num();++At) if(Free[At]&&FVector::DistSquared(P,Position(At))<Distance)
            { Distance=FVector::DistSquared(P,Position(At)); Best=At; }
            return Best;
        };
        const int32 Start=Nearest(FVector(Lead+100.f,0,0)); if(Start==INDEX_NONE) return false;
        const auto ClearLine=[&](const FVector& A,const FVector& B)
        {
            FWHCaveCorridorStateStruct Check;
            Check.Paths.AddDefaulted_GetRef().Points={A,B};
            for(const auto& Rock:S.Rocks) if(!WHCaveCorridor::HasRockClearance(Check,Rock,Clearance)) return false;
            return true;
        };
        TArray<FWHCaveCorridorPathStruct> Paths;
        for(int32 Exit=0;Exit<3;++Exit)
        {
            const FVector Door=Exit==0?FVector(S.Depth,0,0):FVector(S.Depth*0.5f,(Exit==1?-1.f:1.f)*S.Width*0.5f,0);
            FVector Inner=Door;
            if(Exit==0) Inner.X-=Lead+100.f; else Inner.Y+=(Exit==1?1.f:-1.f)*(Lead+100.f);
            const int32 Goal=Nearest(Inner); if(Goal==INDEX_NONE) return false;
            // 좌우 출구는 입구에서 별도 길을 넓게 내지 않고 주 동선 중간에서 갈라진다.
            int32 PathStart=Start;
            FVector Fork=FVector::ZeroVector;
            if(Exit!=0)
            {
                Fork=Paths[0].Points[1];
                for(int32 I=1;I<Paths[0].Points.Num();++I)
                {
                    const FVector A=Paths[0].Points[I-1],B=Paths[0].Points[I];
                    if(A.X<=S.Depth*0.5f&&B.X>=S.Depth*0.5f&&B.X>A.X)
                    { Fork=FMath::Lerp(A,B,(S.Depth*0.5f-A.X)/(B.X-A.X)); break; }
                }
                PathStart=Nearest(Fork); if(PathStart==INDEX_NONE) return false;
            }
            TArray<int32> Parent; Parent.Init(INDEX_NONE,Free.Num()); Parent[PathStart]=PathStart;
            TArray<int32> Queue; Queue.Add(PathStart);
            for(int32 Head=0;Head<Queue.Num()&&Parent[Goal]==INDEX_NONE;++Head)
            {
                const int32 At=Queue[Head],X=At%S.Columns,Y=At/S.Columns;
                for(const FIntPoint D:{FIntPoint(1,0),FIntPoint(0,1),FIntPoint(0,-1),FIntPoint(1,1),FIntPoint(1,-1),FIntPoint(-1,0),FIntPoint(-1,1),FIntPoint(-1,-1)})
                {
                    const int32 NX=X+D.X,NY=Y+D.Y,Next=NX+NY*S.Columns;
                    if(NX>=0&&NY>=0&&NX<S.Columns&&NY<S.Rows&&Free[Next]&&Parent[Next]==INDEX_NONE
                        &&(Exit!=0||FMath::Abs(Position(Next).Y)<S.Width*0.30f)
                        &&ClearLine(Position(At),Position(Next)))
                    { Parent[Next]=At; Queue.Add(Next); }
                }
            }
            if(Parent[Goal]==INDEX_NONE) return false;
            TArray<FVector> Raw;
            for(int32 At=Goal;;At=Parent[At]) { Raw.Add(Position(At)); if(At==PathStart) break; }
            Algo::Reverse(Raw);
            auto& Path=Paths.AddDefaulted_GetRef(); Path.Points.Add(Fork); Path.Points.Add(Raw[0]);
            for(int32 At=0;At+1<Raw.Num();)
            {
                int32 Next=Raw.Num()-1;
                while(Next>At+1&&!ClearLine(Raw[At],Raw[Next])) --Next;
                Path.Points.Add(Raw[Next]); At=Next;
            }
            Path.Points.Add(Door);
            for(int32 I=1;I<Path.Points.Num();++I) if(!ClearLine(Path.Points[I-1],Path.Points[I])) return false;
        }
        S.Paths=MoveTemp(Paths); return true;
    }
    
    FWHCaveCorridorRockStruct MakeConfiguredRock(const FWHCaveCorridorSettingsStruct& Settings, UStaticMesh* Mesh, FVector Anchor, float Yaw, float BaseScale, float Embed)
    {
        FVector Scale(BaseScale);
        FVector Offset = FVector::ZeroVector;
        FQuat AdditionalRotation = FQuat::Identity;

        for (const auto& Entry : Settings.MeshScaleOverrides)
        {
            if (Entry.Mesh == Mesh)
            {
                Scale *= Entry.Scale3D * Entry.ScaleMultiplier;
                Offset = Entry.Offset;
                AdditionalRotation = Entry.RotationOffset.Quaternion();
                break;
            }
        }

        const auto Bounds = Mesh->GetBounds();
        const FQuat Turn = FRotator(0, Yaw, 0).Quaternion();
        const FQuat Rotation = (Turn * AdditionalRotation).GetNormalized();

        const FVector Extent = FBox(-Bounds.BoxExtent * Scale, Bounds.BoxExtent * Scale) .TransformBy(FTransform(AdditionalRotation)) .GetExtent();

        FWHCaveCorridorRockStruct Rock;
        Rock.Mesh = Mesh;
        Rock.Yaw = Yaw;

        Rock.Center = Anchor + Turn.RotateVector(FVector(Offset.X, Offset.Y, 0));
        Rock.Center.Z = 0;

        Rock.HalfFootprint = FVector2D(Extent.X, Extent.Y);
        Rock.Radius = Rock.HalfFootprint.Size();

        const FVector Center = Rock.Center + FVector(0, 0,Settings.FloorZ + Extent.Z - Embed + Offset.Z);

        Rock.Transform = FTransform(Rotation,Center - Rotation.RotateVector(Bounds.Origin * Scale),
            Scale);

        return Rock;
    }
}

FVector WHCaveCorridor::CellCenter(const FWHCaveCorridorStateStruct& S,int32 X,int32 Y)
{ return FVector((X+0.5f)*S.Depth/S.Columns,-S.Width*0.5f+(Y+0.5f)*S.Width/S.Rows,S.FloorZ); }

float WHCaveCorridor::DistanceToRoutes(const FWHCaveCorridorStateStruct& S,const FVector& P)
{
    double Best=TNumericLimits<double>::Max(); FVector V=P; V.Z=0;
    for(const auto& Path:S.Paths) for(int32 I=1;I<Path.Points.Num();++I)
        Best=FMath::Min(Best,FMath::PointDistToSegmentSquared(V,Path.Points[I-1],Path.Points[I]));
    return float(FMath::Sqrt(Best));
}

bool WHCaveCorridor::HasRockClearance(const FWHCaveCorridorStateStruct& S,const FWHCaveCorridorRockStruct& Rock,float Clearance)
{
    const FQuat Turn=FRotator(0,-Rock.Yaw,0).Quaternion();
    const float HX=Rock.HalfFootprint.X,HY=Rock.HalfFootprint.Y;
    const FVector Corners[]={FVector(-HX,-HY,0),FVector(HX,-HY,0),FVector(HX,HY,0),FVector(-HX,HY,0)};
    for(const auto& Path:S.Paths) for(int32 I=1;I<Path.Points.Num();++I)
    {
        const FVector A=Turn.RotateVector(Path.Points[I-1]-Rock.Center),B=Turn.RotateVector(Path.Points[I]-Rock.Center);
        if((FMath::Abs(A.X)<=HX&&FMath::Abs(A.Y)<=HY)||(FMath::Abs(B.X)<=HX&&FMath::Abs(B.Y)<=HY)) return false;
        for(int32 Edge=0;Edge<4;++Edge)
        {
            FVector P,Q; FMath::SegmentDistToSegmentSafe(A,B,Corners[Edge],Corners[(Edge+1)%4],P,Q);
            if(FVector::DistSquared(P,Q)<FMath::Square(double(Clearance))) return false;
        }
    }
    return true;
}

bool WHCaveCorridor::AllDoorsConnected(const FWHCaveCorridorStateStruct& S)
{
    if(S.Columns<3||S.Rows<3||S.Cells.Num()!=S.Columns*S.Rows) return false;
    const int32 Start=(S.Rows/2)*S.Columns; if(S.Cells[Start]) return false;
    TBitArray<> Seen(false,S.Cells.Num()); Seen[Start]=true; TArray<int32> Queue; Queue.Add(Start);
    for(int32 Head=0;Head<Queue.Num();++Head)
    {
        const int32 At=Queue[Head],X=At%S.Columns,Y=At/S.Columns;
        for(const FIntPoint D:{FIntPoint(1,0),FIntPoint(-1,0),FIntPoint(0,1),FIntPoint(0,-1)})
        {
            const int32 NX=X+D.X,NY=Y+D.Y,Next=NX+NY*S.Columns;
            if(NX>=0&&NY>=0&&NX<S.Columns&&NY<S.Rows&&!Seen[Next]&&!S.Cells[Next])
            { Seen[Next]=true; Queue.Add(Next); }
        }
    }
    return Seen[(S.Rows/2)*S.Columns+S.Columns-1]&&Seen[S.Columns/2]&&Seen[(S.Rows-1)*S.Columns+S.Columns/2];
}

bool WHCaveCorridor::Generate(FWHCaveCorridorStateStruct& Out,const FWHCaveCorridorSettingsStruct& P,int32 Seed,FString& Reason)
{
    Out=FWHCaveCorridorStateStruct(); Reason.Reset();
    const float Values[]={P.Depth,P.Width,P.PassageWidth,P.BendAmount,P.DoorClearance,P.Openness,P.FloorZ,P.CeilingZ,P.MinimumRockDiameter,P.MaximumRockDiameter};
    for(float V:Values) if(!FMath::IsFinite(V)) { Reason=TEXT("설정에 유효하지 않은 숫자가 있습니다."); return false; }
    if(P.Depth<3000||P.Width<3000||P.Depth>10000||P.Width>10000||P.PassageWidth<300
        ||P.PassageWidth>FMath::Min(P.Depth,P.Width)*0.25f||P.DoorClearance<300||P.DoorClearance>P.Depth*0.25f
        ||P.BendAmount<0||P.BendAmount>P.Width*0.38f||P.MaxRockCount<4||P.MaxRockCount>32
        ||P.MinimumRockDiameter<500||P.MaximumRockDiameter<P.MinimumRockDiameter||P.MaximumRockDiameter>2400
        ||P.CeilingZ-P.FloorZ<800||P.Meshes.IsEmpty())
    { Reason=TEXT("방 크기·통로 폭·바위 크기·메시 목록을 확인하세요. 내부 바위는 최대 32개입니다."); return false; }
    for(UStaticMesh* Mesh:P.Meshes) if(!Mesh||Mesh->GetBounds().BoxExtent.GetMin()<1.f)
    { Reason=TEXT("Rock Meshes에 유효한 큰 바위 메시를 지정하세요."); return false; }
    for(UStaticMesh* Mesh:P.WallMeshes) if(!Mesh||Mesh->GetBounds().BoxExtent.GetMin()<1.f)
    { Reason=TEXT("Wall Meshes에 유효한 큰 입체 바위 메시를 지정하세요."); return false; }
    
    TSet<UStaticMesh*> RegisteredMeshes;

    for (const auto& Entry : P.MeshScaleOverrides)
    {
        if (!Entry.Mesh) continue;

        if (RegisteredMeshes.Contains(Entry.Mesh)
            || !FMath::IsFinite(Entry.ScaleMultiplier)
            || Entry.ScaleMultiplier <= 0.f
            || Entry.Scale3D.ContainsNaN()
            || Entry.Scale3D.GetMin() <= 0.0
            || Entry.RotationOffset.ContainsNaN()
            || Entry.Offset.ContainsNaN())
        {
            Reason = TEXT(
                "메시별 배율·회전·위치 또는 중복 메시를 확인하세요.");
            return false;
        }

        RegisteredMeshes.Add(Entry.Mesh);
    }
    
    FRandomStream R(Seed);
    Out.Seed=Seed; Out.Depth=P.Depth; Out.Width=P.Width; Out.PassageWidth=P.PassageWidth; Out.FloorZ=P.FloorZ;
    Out.Columns=FMath::RoundToInt(P.Depth/50.f)|1; Out.Rows=FMath::RoundToInt(P.Width/50.f)|1;
    Out.Style=P.Style==EWHCaveCorridorStyleType::Random?EWHCaveCorridorStyleType(R.RandRange(1,2)):P.Style;
    
    const float Mirror=R.RandRange(0,1)?1.f:-1.f,Lead=P.DoorClearance;
    const float Amplitude=P.BendAmount*R.FRandRange(0.85f,1.05f),Skew=R.FRandRange(-0.05f,0.05f)*P.Width,Warp=R.FRandRange(-0.18f,0.18f);
    const auto YAt=[&](float X)
    {
        const float T=FMath::Clamp((X-Lead)/(P.Depth-2*Lead),0.f,1.f);
        const float U=T+Warp*FMath::Sin(2*PI*T)/(2*PI),Envelope=FMath::Sin(PI*T);
        return Mirror*(-Amplitude*FMath::Sin(2*PI*U)*Envelope+Skew*Envelope*Envelope);
    };
    
    auto& Main=Out.Paths.AddDefaulted_GetRef(); const int32 Samples=FMath::CeilToInt(P.Depth/40.f);
    for(int32 I=0;I<=Samples;++I) { const float X=P.Depth*I/Samples; Main.Points.Add(FVector(X,YAt(X),0)); }
    
    for(int32 Side=0;Side<2;++Side)
    {
        const float Sign=Side?1.f:-1.f;
        // 좌우 출구는 해당 방향으로 굽은 구간에서 연결한다. 중앙 전체를 비우지 않는다.
        const float RootX=P.Depth*(Sign*Mirror<0?R.FRandRange(0.27f,0.34f):R.FRandRange(0.64f,0.71f));
        const FVector Root(RootX,YAt(RootX),0),Approach(P.Depth*0.5f,Sign*(P.Width*0.5f-Lead),0);
        const TArray<FVector> Controls={Root,Root+FVector(0,Sign*P.Width*0.1f,0),Approach-FVector(0,Sign*Lead,0),Approach};
        
        auto& Path=Out.Paths.AddDefaulted_GetRef();
        
        for(int32 I=0;I<=60;++I) Path.Points.Add(Bezier(Controls,float(I)/60));
        for(int32 I=1;I<=15;++I) Path.Points.Add(FMath::Lerp(Approach,FVector(P.Depth*0.5f,Sign*P.Width*0.5f,0),float(I)/15));
    }
    
    TArray<FCandidate> Candidates;
    const float MinRadius=P.MinimumRockDiameter*0.5f,MaxRadius=P.MaximumRockDiameter*0.5f;
    for(int32 Y=0;Y<Out.Rows;++Y) for(int32 X=0;X<Out.Columns;++X)
    {
        FVector V=CellCenter(Out,X,Y); V.Z=0;
        const float Edge=FMath::Min(FMath::Min(float(V.X),P.Depth-float(V.X)),P.Width*0.5f-FMath::Abs(float(V.Y)));
        float Radius=FMath::Min(DistanceToRoutes(Out,V)-P.PassageWidth*0.5f-90.f,Edge-130.f);
        // 문 앞은 통로와 별도로 진입 공간을 확보한다.
        const float DoorReserve=P.PassageWidth*0.5f+Lead;
        for(const FVector& Door:{FVector(0,0,0),FVector(P.Depth,0,0),FVector(P.Depth*0.5f,-P.Width*0.5f,0),FVector(P.Depth*0.5f,P.Width*0.5f,0)})
            Radius=FMath::Min(Radius,float(FVector::Distance(V,Door))-DoorReserve);
        if(Radius>=MinRadius) Candidates.Add({V,FMath::Min(Radius,MaxRadius),float(R.FRandRange(0.9f,1.1f))});
    }
    const int32 Target=FMath::Clamp(FMath::RoundToInt(P.MaxRockCount*(1.f-FMath::Clamp(P.Openness,0.f,1.f)*0.35f)),4,P.MaxRockCount);
    // 먼저 두 개의 긴 대각선 암벽 줄기를 만든다. 큰 빈 공간 점수만으로 모서리에 몰리지 않게 한다.
    FVector Anchors[]={
        FVector(P.Depth*0.31f,Mirror*P.Width*0.01f,0),FVector(P.Depth*0.36f,Mirror*P.Width*0.13f,0),
        FVector(P.Depth*0.40f,Mirror*P.Width*0.22f,0),FVector(P.Depth*0.60f,-Mirror*P.Width*0.22f,0),
        FVector(P.Depth*0.64f,-Mirror*P.Width*0.13f,0),FVector(P.Depth*0.69f,-Mirror*P.Width*0.01f,0)};
    
    for(int32 Index=0;Index<UE_ARRAY_COUNT(Anchors);++Index)
    {
        FVector& Anchor=Anchors[Index];
        Anchor.Y*=P.BendAmount/1500.f;
        Anchor.X+=R.FRandRange(-50.f,50.f);
        Anchor.Y+=R.FRandRange(-60.f,60.f)*P.BendAmount/1500.f;
    }
    
    // 큰 입체 바위를 이어 두 개의 긴 곡선 암벽을 만든다. 칸별 채우기나 세로 쌓기는 없다.
    for(int32 Pick=0;Pick<UE_ARRAY_COUNT(Anchors)&&Out.Rocks.Num()<Target&&!P.WallMeshes.IsEmpty();++Pick)
    {
        UStaticMesh* Mesh=P.WallMeshes[Pick%P.WallMeshes.Num()]; const auto Bounds=Mesh->GetBounds();
        // 곡선은 바위 중심의 연결로 만든다. 대각 회전으로 경계가 불필요하게 넓어지는 것을 피한다.
        const float Yaw=(Pick%2?180.f:0.f)+R.FRandRange(-8.f,8.f);
        const float Scale = FMath::Min(
    R.FRandRange(
        P.MaximumRockDiameter * 0.60f,
        P.MaximumRockDiameter * 0.75f)
        / (Bounds.BoxExtent.X * 2.f),
    (P.CeilingZ - P.FloorZ + 60.f)
        / (Bounds.BoxExtent.Z * 2.f));
        FWHCaveCorridorRockStruct BestRock; float BestScore=FLT_MAX;
        
        for(int32 Y=0;Y<Out.Rows;++Y) for(int32 X=0;X<Out.Columns;++X)
        {
            FVector Center=CellCenter(Out,X,Y); Center.Z=0;
            const float Distance=FVector::Distance(Center,Anchors[Pick]); if(Distance>250.f||Distance>=BestScore) continue;
            bool bOverlaps=false;
            for(const auto& Old:Out.Rocks) bOverlaps|=FVector::Distance(Center,Old.Center)<100.f;
            if(bOverlaps) continue;
            FWHCaveCorridorRockStruct Rock = MakeConfiguredRock(P, Mesh, Center, Yaw, Scale, 60.f);
            const FQuat FlatTurn=FRotator(0,Yaw,0).Quaternion(); bool bInside=true;
            
            for(float SX:{-1.f,1.f}) for(float SY:{-1.f,1.f})
            {
                const FVector Corner = Rock.Center + FlatTurn.RotateVector(FVector(SX * Rock.HalfFootprint.X,SY * Rock.HalfFootprint.Y, 0));
                bInside&=Corner.X>130.f&&Corner.X<P.Depth-130.f&&FMath::Abs(Corner.Y)<P.Width*0.5f-130.f;
            }
            
            if(!bInside) continue;
            // 네 문 앞의 짧은 진입 구간만 고정 보호한다. 내부에서는 완성된 암벽을 따라 길을 검사한다.
            FWHCaveCorridorStateStruct Doors;
            const float EntranceLead=P.DoorClearance;
            Doors.Paths.AddDefaulted_GetRef().Points={FVector(0,0,0),FVector(EntranceLead,0,0)};
            Doors.Paths.AddDefaulted_GetRef().Points={FVector(P.Depth,0,0),FVector(P.Depth-EntranceLead,0,0)};
            Doors.Paths.AddDefaulted_GetRef().Points={FVector(P.Depth*0.5f,-P.Width*0.5f,0),FVector(P.Depth*0.5f,-P.Width*0.5f+P.DoorClearance,0)};
            Doors.Paths.AddDefaulted_GetRef().Points={FVector(P.Depth*0.5f,P.Width*0.5f,0),FVector(P.Depth*0.5f,P.Width*0.5f-P.DoorClearance,0)};
            if(!HasRockClearance(Doors,Rock,P.PassageWidth*0.5f+60.f)) continue;
            BestScore=Distance; BestRock=Rock;
        }
        if(BestScore<FLT_MAX) Out.Rocks.Add(BestRock);
    }
    
    if(!Out.Rocks.IsEmpty())
    {
        bool bRoutes=false;
        // 큰 조각은 상한 치수 안에서만 줄이며, 지정한 통로 폭을 먼저 지킨다.
        for(int32 Attempt=0;Attempt<7&&!bRoutes;++Attempt)
        {
            bRoutes = FindRockRoutes(Out, P.DoorClearance);
            if (bRoutes) break;

            // 끄면 지정한 크기를 몰래 줄이지 않고 생성 실패로 알린다.
            if (!P.bAllowAutomaticRockShrink) break;

            for (auto& Rock : Out.Rocks)
            {
                Rock.HalfFootprint *= 0.9f;
                Rock.Radius *= 0.9f;

                const FVector OldScale = Rock.Transform.GetScale3D();
                const FVector NewScale = OldScale * 0.9f;
                const auto Bounds = Rock.Mesh->GetBounds();
                const FQuat Rotation = Rock.Transform.GetRotation();

                const double OldZExtent = FMath::Abs(Rotation.GetAxisX().Z) * Bounds.BoxExtent.X * OldScale.X
                    + FMath::Abs(Rotation.GetAxisY().Z) * Bounds.BoxExtent.Y * OldScale.Y
                    + FMath::Abs(Rotation.GetAxisZ().Z) * Bounds.BoxExtent.Z * OldScale.Z;

                FVector Center = Rock.Transform.TransformPosition(Bounds.Origin);
                Center.Z -= OldZExtent * 0.1;

                Rock.Transform = FTransform(Rotation, Center - Rotation.RotateVector(Bounds.Origin * NewScale), NewScale);
            }
        }
        if(!bRoutes) { Reason=TEXT("긴 암벽과 세 출구의 통로 폭을 함께 확보하지 못했습니다. 암벽 크기를 줄여 주세요."); return false; }
    }
    
    // 완성된 암벽 사이에서 확보한 길을 보존하며 나머지 큰 바위를 소수만 더 놓는다.
    Candidates.Reset();
    for(int32 Y=0;Y<Out.Rows;++Y) for(int32 X=0;X<Out.Columns;++X)
    {
        FVector V=CellCenter(Out,X,Y); V.Z=0;
        const float Edge=FMath::Min(FMath::Min(float(V.X),P.Depth-float(V.X)),P.Width*0.5f-FMath::Abs(float(V.Y)));
        const float Radius=FMath::Min(DistanceToRoutes(Out,V)-P.PassageWidth*0.5f-90.f,Edge-130.f);
        if(Radius>=MinRadius) Candidates.Add({V,FMath::Min(Radius,MaxRadius),float(R.FRandRange(0.9f,1.1f))});
    }
    
    for(int32 Pick=0;Pick<Target&&Out.Rocks.Num()<Target;++Pick)
    {
        int32 Best=INDEX_NONE; float BestScore=-FLT_MAX;
        for(int32 I=0;I<Candidates.Num();++I)
        {
            const auto& C=Candidates[I]; bool bFits=true; float Near=FLT_MAX,Sum=0;
            for(const auto& Rock:Out.Rocks)
            {
                const float Distance=FVector::Distance(C.Center,Rock.Center);
                if(Distance<(C.Radius+Rock.Radius)*0.52f) { bFits=false; break; }
                if(Distance<Near) { Near=Distance; Sum=C.Radius+Rock.Radius; }
            }
            if(!bFits) continue;
            float Score=C.Radius*C.Noise;
            if(Near<Sum*1.05f) Score+=800.f-FMath::Abs(Near-Sum*0.67f)*0.2f;
            if(Score>BestScore) { BestScore=Score; Best=I; }
        }
        if(Best==INDEX_NONE) break;
        const FCandidate Chosen=Candidates[Best]; Candidates.RemoveAt(Best);
        UStaticMesh* Mesh=P.Meshes[Pick%P.Meshes.Num()];
        if(Out.Style==EWHCaveCorridorStyleType::MixedObstacles) Mesh=P.Meshes[R.RandRange(0,P.Meshes.Num()-1)];
        const auto Bounds=Mesh->GetBounds(); const float SourceRadius=FVector2D(Bounds.BoxExtent.X,Bounds.BoxExtent.Y).Size();
        
        const float Scale = FMath::Min(Chosen.Radius / SourceRadius, (P.CeilingZ - P.FloorZ + 80.f)/ (Bounds.BoxExtent.Z * 2.f));
        
        const float Yaw=R.FRandRange(-25.f,25.f)+(YAt(Chosen.Center.X+30)-YAt(Chosen.Center.X-30)>0?40.f:-40.f);
        auto& Rock = Out.Rocks.AddDefaulted_GetRef();

        Rock = MakeConfiguredRock(
            P, Mesh, Chosen.Center, Yaw, Scale, 100.f);
        
            //검사
        const float Angle = FMath::DegreesToRadians(Rock.Yaw);
        const float C = FMath::Abs(FMath::Cos(Angle));
        const float S = FMath::Abs(FMath::Sin(Angle));

        const float ExtentX = C * Rock.HalfFootprint.X + S * Rock.HalfFootprint.Y;
        const float ExtentY = S * Rock.HalfFootprint.X + C * Rock.HalfFootprint.Y;

        const bool bInside = Rock.Center.X - ExtentX > 130.f && Rock.Center.X + ExtentX < P.Depth - 130.f && FMath::Abs(Rock.Center.Y) + ExtentY < P.Width * 0.5f - 130.f;

        if (!bInside || !HasRockClearance(Out, Rock, P.PassageWidth * 0.5f + 90.f))
        {
            Out.Rocks.Pop(EAllowShrinking::No);
            continue;
        }
    }
    
    Out.Cells.Init(0,Out.Columns*Out.Rows);
    const float HalfDiagonal=FVector2D(P.Depth/Out.Columns,P.Width/Out.Rows).Size()*0.5f;
    for(int32 Y=0;Y<Out.Rows;++Y) for(int32 X=0;X<Out.Columns;++X)
    {
        FVector V=CellCenter(Out,X,Y); V.Z=0;
        for(const auto& Rock:Out.Rocks)
        {
            const FVector Local=FRotator(0,-Rock.Yaw,0).Quaternion().RotateVector(V-Rock.Center);
            const double DX=FMath::Max(0.0,FMath::Abs(Local.X)-Rock.HalfFootprint.X),DY=FMath::Max(0.0,FMath::Abs(Local.Y)-Rock.HalfFootprint.Y);
            if(DX*DX+DY*DY<HalfDiagonal*HalfDiagonal) { Out.Cells[X+Y*Out.Columns]=1; break; }
        }
    }
    
    Out.bReady=Out.Rocks.Num()>=4&&AllDoorsConnected(Out);
    if(!Out.bReady) Reason=TEXT("큰 바위를 배치할 여유가 부족합니다. 바위 크기나 통로 폭을 조정하세요.");
    return Out.bReady;
}
