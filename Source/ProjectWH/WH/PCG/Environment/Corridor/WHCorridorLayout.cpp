#include "WHCorridorLayout.h"

namespace
{
    bool HasExit(uint8 Mask, EDungeonRoomSideType Side)
    {
        return (Mask & uint8(1 << uint8(Side))) != 0;
    }

    FVector Port(const FWHCorridorStateStruct& State, EDungeonRoomSideType Side)
    {
        switch (Side)
        {
        case EDungeonRoomSideType::Back: return FVector(0, 0, 0);
        case EDungeonRoomSideType::Front: return FVector(State.Depth, 0, 0);
        case EDungeonRoomSideType::Left: return FVector(State.Depth * 0.5f, -State.Width * 0.5f, 0);
        default: return FVector(State.Depth * 0.5f, State.Width * 0.5f, 0);
        }
    }


}

float WHCorridor::WallRadius(const FWHCorridorStateStruct& State, const FWHCorridorWallStruct& Wall, int32 PointIndex)
{
    return Wall.HalfWidths.IsValidIndex(PointIndex) ? Wall.HalfWidths[PointIndex] : State.WallThickness * 0.5f;
}

float WHCorridor::DistanceToWalls(const FWHCorridorStateStruct& State, const FVector& Point)
{
    double Best = TNumericLimits<double>::Max();
    for (const FWHCorridorWallStruct& Wall : State.Walls)
        for (int32 Index = 1; Index < Wall.Points.Num(); ++Index)
        {
            const float Radius = FMath::Max(WallRadius(State, Wall, Index - 1), WallRadius(State, Wall, Index));
            Best = FMath::Min(Best, FMath::Sqrt(FMath::PointDistToSegmentSquared(Point,
                Wall.Points[Index - 1], Wall.Points[Index])) - Radius);
        }
    return float(Best);
}

bool WHCorridor::HasWallClearance(const FWHCorridorStateStruct& State, const FVector& Start, const FVector& End, float Radius)
{
    for (const FWHCorridorWallStruct& Wall : State.Walls)
        for (int32 Index = 1; Index < Wall.Points.Num(); ++Index)
        {
            FVector OnPath, OnWall;
            FMath::SegmentDistToSegmentSafe(Start, End, Wall.Points[Index - 1], Wall.Points[Index], OnPath, OnWall);
            const float RockRadius = FMath::Max(WallRadius(State, Wall, Index - 1), WallRadius(State, Wall, Index));
            if (FVector::DistSquared(OnPath, OnWall) < FMath::Square(double(Radius + RockRadius))) return false;
        }
    return true;
}

bool WHCorridor::Generate(FWHCorridorStateStruct& OutState, const FWHCorridorSettingsStruct& Settings, int32 Seed, FString& OutReason)
{
    OutState = FWHCorridorStateStruct();
    OutReason.Reset();
    const float Values[] = {Settings.Depth, Settings.Width, Settings.WallHeight, Settings.WallThickness,
        Settings.PassageWidth, Settings.TurnReach, Settings.CurveBend, Settings.DiagonalSlant};
    for (float Value : Values)
        if (!FMath::IsFinite(Value)) { OutReason = TEXT("설정에 유효하지 않은 숫자가 있습니다."); return false; }
    if (Settings.Depth < 2000.f || Settings.Width < 2000.f || Settings.WallHeight < 400.f
        || Settings.WallThickness < 100.f || Settings.PassageWidth < 200.f
        || Settings.DividerCount < 1 || Settings.DividerCount > 16
        || !HasExit(Settings.ExitMask, EDungeonRoomSideType::Back)
        || (Settings.ExitMask & ~uint8(1 << uint8(EDungeonRoomSideType::Back))) == 0)
    {
        OutReason = TEXT("방은 최소 2000cm, 굽이는 1~16회이며 Back과 다른 출입구 하나 이상이 필요합니다.");
        return false;
    }
    const float Lead = FMath::Max(420.f, Settings.PassageWidth * 0.7f);
    const float Run = Settings.Depth - Lead * 2.f;
    if (Run / Settings.DividerCount < Settings.PassageWidth + Settings.WallThickness * 0.4f
        || Settings.Width < Settings.PassageWidth + Settings.WallThickness * 2.f + 280.f)
    {
        OutReason = TEXT("굽이 횟수·암벽 두께·통로 폭에 비해 방이 작습니다. 왕복 통로로 대체하거나 굽이를 줄이지 않습니다.");
        return false;
    }
    const int32 Attempts = FMath::Clamp(Settings.Attempts, 1, 32);
    for (int32 Attempt = 0; Attempt < Attempts; ++Attempt)
    {
        FWHCorridorStateStruct Candidate;
        Candidate.Seed = Seed;
        Candidate.Depth = Settings.Depth;
        Candidate.Width = Settings.Width;
        Candidate.WallHeight = Settings.WallHeight;
        Candidate.WallThickness = Settings.WallThickness;
        Candidate.PassageWidth = Settings.PassageWidth;
        Candidate.ExitMask = Settings.ExitMask;
        Candidate.bCeiling = Settings.bCeiling;
        FRandomStream Random(int32(HashCombine(GetTypeHash(Seed), GetTypeHash(Attempt))));
        const float Side = Random.RandRange(0, 1) ? 1.f : -1.f;
        const float Amplitude = Side * Settings.CurveBend * FMath::Clamp(Settings.TurnReach, 0.5f, 1.f)
            * Random.FRandRange(0.88f, 1.08f);
        const float Slant = Random.FRandRange(-1.f, 1.f) * Settings.DiagonalSlant;
        const float PhaseWarp = Random.FRandRange(-0.12f, 0.12f);
        // X는 항상 증가한다. 입구/출구 앞의 직진 구간을 제외하고 넓은 S/C 곡선으로만 굽는다.
        const auto RouteY = [&](float X)
        {
            const float T = FMath::Clamp((X - Lead) / Run, 0.f, 1.f);
            const float U = T + PhaseWarp * FMath::Sin(2.f * PI * T) / (2.f * PI);
            const float Envelope = FMath::Sin(PI * T);
            return Amplitude * FMath::Sin(PI * Settings.DividerCount * U) * Envelope
                + Slant * Envelope * Envelope;
        };
        FWHCorridorPathStruct PlannedPath;
        PlannedPath.ExitSide = EDungeonRoomSideType::Front;
        const int32 Samples = FMath::CeilToInt(Settings.Depth / 55.f);
        for (int32 Index = 0; Index <= Samples; ++Index)
        {
            const float X = Settings.Depth * Index / Samples;
            PlannedPath.Points.Add(FVector(X, RouteY(X), 0));
        }
        // 암벽은 전진 곡선을 따라 길이와 폭이 다른 덩어리로 나눈다.
        // 양쪽 분할 위치를 엇갈리게 해 일정한 칸막이나 대칭 레인을 만들지 않는다.
        bool bInside = true;
        for (int32 Flank = 0; Flank < 2; ++Flank)
        {
            const float Sign = Flank == 0 ? -1.f : 1.f;
            const int32 Chunks = Settings.DividerCount + (Flank == 0 ? 1 : 0);
            const float StartX = Lead + Random.FRandRange(30.f, 120.f);
            const float EndX = Settings.Depth - Lead - Random.FRandRange(30.f, 120.f);
            const float Span = EndX - StartX;
            TArray<float> Cuts;
            Cuts.Add(0.f);
            for (int32 Cut = 1; Cut < Chunks; ++Cut)
                Cuts.Add((Cut + Random.FRandRange(-0.18f, 0.18f)) / Chunks);
            Cuts.Add(1.f);
            for (int32 Chunk = 0; Chunk < Chunks; ++Chunk)
            {
                const float Gap = Random.FRandRange(70.f, 140.f);
                const float A = StartX + Span * Cuts[Chunk] + (Chunk == 0 ? 0.f : Gap);
                const float B = StartX + Span * Cuts[Chunk + 1] - (Chunk == Chunks - 1 ? 0.f : Gap);
                if (B - A < 220.f) { bInside = false; break; }
                const int32 Segments = FMath::Max(2, FMath::CeilToInt((B - A) / 95.f));
                const float BodyScale = Random.FRandRange(0.85f, 1.f);
                const float Pocket = Random.FRandRange(20.f, 110.f);
                FWHCorridorWallStruct& Wall = Candidate.Walls.AddDefaulted_GetRef();
                for (int32 Sample = 0; Sample <= Segments; ++Sample)
                {
                    const float Alpha = float(Sample) / Segments;
                    const float X = FMath::Lerp(A, B, Alpha);
                    const float Radius = Settings.WallThickness * 0.5f * BodyScale
                        * (0.68f + 0.32f * FMath::Sin(PI * Alpha));
                    const float Slope = (RouteY(X + 12.f) - RouteY(X - 12.f)) / 24.f;
                    const float Offset = (Settings.PassageWidth * 0.5f + Radius + 230.f)
                        * FMath::Sqrt(1.f + Slope * Slope) + Pocket * FMath::Sin(PI * Alpha);
                    const FVector Point(X, RouteY(X) + Sign * Offset, 0);
                    Wall.Points.Add(Point);
                    Wall.HalfWidths.Add(Radius);
                    bInside &= Point.X - Radius >= Candidate.OuterThickness
                        && Point.X + Radius <= Settings.Depth - Candidate.OuterThickness
                        && FMath::Abs(Point.Y) + Radius <= Settings.Width * 0.5f - Candidate.OuterThickness;
                }
            }
        }
        // 측면 문을 사용하는 방에서는 주 동선에서 그 문으로 이어지는 짧은 연결로를 비운다.
        // 암벽에 구멍만 뚫고 먼 우회로를 찾지 않도록 실제 통로 폭만큼 잘라낸다.
        for (EDungeonRoomSideType Exit : {EDungeonRoomSideType::Left, EDungeonRoomSideType::Right})
        {
            if (!HasExit(Candidate.ExitMask, Exit)) continue;
            const FVector BranchStart(Settings.Depth * 0.5f, RouteY(Settings.Depth * 0.5f), 0);
            const FVector BranchEnd = Port(Candidate, Exit);
            TArray<FWHCorridorWallStruct> CutWalls;
            for (const FWHCorridorWallStruct& Wall : Candidate.Walls)
            {
                FWHCorridorWallStruct RunWall;
                for (int32 Index = 1; Index < Wall.Points.Num(); ++Index)
                {
                    FVector OnBranch, OnWall;
                    FMath::SegmentDistToSegmentSafe(BranchStart, BranchEnd,
                        Wall.Points[Index - 1], Wall.Points[Index], OnBranch, OnWall);
                    const float Radius = FMath::Max(WallRadius(Candidate, Wall, Index - 1), WallRadius(Candidate, Wall, Index));
                    if (FVector::Distance(OnBranch, OnWall) < Radius + Settings.PassageWidth * 0.5f + 30.f)
                    {
                        if (RunWall.Points.Num() > 1) CutWalls.Add(MoveTemp(RunWall));
                        RunWall = FWHCorridorWallStruct();
                        continue;
                    }
                    if (RunWall.Points.IsEmpty())
                    {
                        RunWall.Points.Add(Wall.Points[Index - 1]);
                        RunWall.HalfWidths.Add(WallRadius(Candidate, Wall, Index - 1));
                    }
                    RunWall.Points.Add(Wall.Points[Index]);
                    RunWall.HalfWidths.Add(WallRadius(Candidate, Wall, Index));
                }
                if (RunWall.Points.Num() > 1) CutWalls.Add(MoveTemp(RunWall));
            }
            Candidate.Walls = MoveTemp(CutWalls);
            FWHCorridorPathStruct& Branch = Candidate.Paths.AddDefaulted_GetRef();
            Branch.ExitSide = Exit;
            for (const FVector& Point : PlannedPath.Points)
                if (Point.X < BranchStart.X) Branch.Points.Add(Point);
            Branch.Points.Add(BranchStart);
            const int32 BranchSamples = FMath::CeilToInt(FVector::Distance(BranchStart, BranchEnd) / 55.f);
            for (int32 Index = 1; Index <= BranchSamples; ++Index)
                Branch.Points.Add(FMath::Lerp(BranchStart, BranchEnd, float(Index) / BranchSamples));
        }
        bool bRouteClear = bInside;
        for (int32 Index = 1; Index < PlannedPath.Points.Num() && bRouteClear; ++Index)
        {
            const FVector A = PlannedPath.Points[Index - 1], B = PlannedPath.Points[Index];
            bRouteClear = HasWallClearance(Candidate, A, B, Settings.PassageWidth * 0.5f)
                && FMath::Abs(B.Y) + Settings.PassageWidth * 0.5f < Settings.Width * 0.5f - Candidate.OuterThickness;
        }
        if (!bRouteClear) continue;
        for (const FWHCorridorPathStruct& Branch : Candidate.Paths)
            for (int32 Index = 1; Index < Branch.Points.Num() && bRouteClear; ++Index)
                bRouteClear = HasWallClearance(Candidate, Branch.Points[Index - 1], Branch.Points[Index], Settings.PassageWidth * 0.5f);
        if (!bRouteClear) continue;
        if (HasExit(Candidate.ExitMask, EDungeonRoomSideType::Front))
        {
            Candidate.Paths.RemoveAll([](const FWHCorridorPathStruct& Path) { return Path.ExitSide == EDungeonRoomSideType::Front; });
            Candidate.Paths.Insert(MoveTemp(PlannedPath), 0);
        }
        Candidate.bReady = !Candidate.Paths.IsEmpty();
        if (Candidate.bReady)
        {
            OutState = MoveTemp(Candidate);
            return true;
        }
    }
    OutReason = TEXT("전진 동선의 폭과 암벽 배치 여유를 확보하지 못했습니다. 굽이 폭·횟수 또는 암벽 두께를 조정하세요.");
    return false;
}

void WHCorridor::MakeFrameTransforms(const FWHCorridorStateStruct& State, TArray<FTransform>& OutTransforms)
{
    OutTransforms.Reset();
    const auto Box = [&](bool bAlongX, float Fixed, float Start, float End, float Bottom, float Height)
    {
        if (End <= Start || Height <= 0) return;
        const FVector Center(bAlongX ? (Start + End) * 0.5f : Fixed, bAlongX ? Fixed : (Start + End) * 0.5f, Bottom + Height * 0.5f);
        OutTransforms.Add(FTransform(FRotator(0, bAlongX ? 0.f : 90.f, 0), Center,
            FVector(End - Start, State.OuterThickness, Height) / 100.f));
    };
    for (EDungeonRoomSideType Side : {EDungeonRoomSideType::Back, EDungeonRoomSideType::Front, EDungeonRoomSideType::Left, EDungeonRoomSideType::Right})
    {
        const bool bAlongX = Side == EDungeonRoomSideType::Left || Side == EDungeonRoomSideType::Right;
        const float Mid = bAlongX ? State.Depth * 0.5f : 0.f;
        const float Start = bAlongX ? State.OuterThickness : -State.Width * 0.5f;
        const float End = bAlongX ? State.Depth - State.OuterThickness : State.Width * 0.5f;
        const float Fixed = bAlongX ? (Side == EDungeonRoomSideType::Left ? -State.Width * 0.5f + State.OuterThickness * 0.5f : State.Width * 0.5f - State.OuterThickness * 0.5f)
            : (Side == EDungeonRoomSideType::Back ? State.OuterThickness * 0.5f : State.Depth - State.OuterThickness * 0.5f);
        if (HasExit(State.ExitMask, Side))
        {
            Box(bAlongX, Fixed, Start, Mid - State.DoorWidth * 0.5f, 0, State.WallHeight);
            Box(bAlongX, Fixed, Mid + State.DoorWidth * 0.5f, End, 0, State.WallHeight);
            Box(bAlongX, Fixed, Mid - State.DoorWidth * 0.5f, Mid + State.DoorWidth * 0.5f, State.DoorHeight, State.WallHeight - State.DoorHeight);
        }
        else Box(bAlongX, Fixed, Start, End, 0, State.WallHeight);
    }
}
