#include "WHMazeGrid.h"
#include "Algo/Reverse.h"

namespace
{
    const FIntPoint Steps[] = { FIntPoint(1, 0), FIntPoint(0, 1), FIntPoint(-1, 0), FIntPoint(0, -1) };

    int32 Neighbor(const FWHMazeGridStruct& Grid, int32 Cell, int32 Direction)
    {
        const int32 X = Cell % Grid.Columns + Steps[Direction].X;
        const int32 Y = Cell / Grid.Columns + Steps[Direction].Y;
        return X >= 0 && X < Grid.Columns && Y >= 0 && Y < Grid.Rows ? Grid.Index(X, Y) : INDEX_NONE;
    }

    void OpenPassage(FWHMazeGridStruct& Grid, int32 Cell, int32 Next, int32 Direction)
    {
        Grid.Passages[Cell] |= uint8(1 << Direction);
        Grid.Passages[Next] |= uint8(1 << ((Direction + 2) % 4));
    }
}

bool FWHMazeGridStruct::IsValid() const
{
    return Columns >= 3 && Columns <= 31 && Rows >= 3 && Rows <= 31
        && Passages.Num() == Columns * Rows;
}

bool FWHMazeGridStruct::IsOpen(int32 Cell, int32 Direction) const
{
    return Passages.IsValidIndex(Cell) && Direction >= 0 && Direction < 4
        && (Passages[Cell] & uint8(1 << Direction)) != 0;
}

TArray<int32> WHMaze::FindPath(const FWHMazeGridStruct& Grid, int32 Start, int32 Goal)
{
    TArray<int32> Path;
    if (!Grid.IsValid() || !Grid.Passages.IsValidIndex(Start) || !Grid.Passages.IsValidIndex(Goal)) return Path;

    TArray<int32> Parents;
    Parents.Init(INDEX_NONE, Grid.Passages.Num());
    TArray<int32> Queue;
    Queue.Add(Start);
    Parents[Start] = Start;
    for (int32 Cursor = 0; Cursor < Queue.Num() && Parents[Goal] == INDEX_NONE; ++Cursor)
    {
        const int32 Cell = Queue[Cursor];
        for (int32 Direction = 0; Direction < 4; ++Direction)
        {
            const int32 Next = Neighbor(Grid, Cell, Direction);
            if (Grid.IsOpen(Cell, Direction) && Next != INDEX_NONE && Parents[Next] == INDEX_NONE)
            {
                Parents[Next] = Cell;
                Queue.Add(Next);
            }
        }
    }
    if (Parents[Goal] == INDEX_NONE) return Path;
    for (int32 Cell = Goal; Cell != Start; Cell = Parents[Cell]) Path.Add(Cell);
    Path.Add(Start);
    Algo::Reverse(Path);
    return Path;
}

bool WHMaze::IsConnected(const FWHMazeGridStruct& Grid)
{
    if (!Grid.IsValid()) return false;
    TArray<bool> Visited;
    Visited.Init(false, Grid.Passages.Num());
    TArray<int32> Queue;
    Queue.Add(0);
    Visited[0] = true;
    for (int32 Cursor = 0; Cursor < Queue.Num(); ++Cursor)
    {
        for (int32 Direction = 0; Direction < 4; ++Direction)
        {
            const int32 Cell = Queue[Cursor];
            if (!Grid.IsOpen(Cell, Direction)) continue;
            const int32 Next = Neighbor(Grid, Cell, Direction);
            if (Next == INDEX_NONE || !Grid.IsOpen(Next, (Direction + 2) % 4)) return false;
            if (!Visited[Next])
            {
                Visited[Next] = true;
                Queue.Add(Next);
            }
        }
    }
    return Queue.Num() == Grid.Passages.Num();
}

bool WHMaze::Generate(FWHMazeGridStruct& OutGrid, int32 Columns, int32 Rows, int32 Seed,
    int32 MinimumSolutionCells, int32 Attempts, float LoopChance)
{
    OutGrid = FWHMazeGridStruct();
    if (Columns < 3 || Columns > 31 || Rows < 3 || Rows > 31) return false;

    int32 BestLength = 0;
    for (int32 Attempt = 0; Attempt < FMath::Clamp(Attempts, 1, 128); ++Attempt)
    {
        const int32 AttemptSeed = Attempt == 0 ? Seed : int32(HashCombine(GetTypeHash(Seed), GetTypeHash(Attempt)));
        FRandomStream Random(AttemptSeed);
        FWHMazeGridStruct Candidate;
        Candidate.Columns = Columns;
        Candidate.Rows = Rows;
        Candidate.Passages.Init(0, Columns * Rows);
        TArray<bool> Visited;
        Visited.Init(false, Columns * Rows);
        TArray<int32> Stack;
        const int32 Start = Candidate.Index(0, Rows / 2);
        Stack.Add(Start);
        Visited[Start] = true;
        while (!Stack.IsEmpty())
        {
            const int32 Cell = Stack.Last();
            TArray<int32, TInlineAllocator<4>> Available;
            for (int32 Direction = 0; Direction < 4; ++Direction)
            {
                const int32 Next = Neighbor(Candidate, Cell, Direction);
                if (Next != INDEX_NONE && !Visited[Next]) Available.Add(Direction);
            }
            if (Available.IsEmpty())
            {
                Stack.Pop(EAllowShrinking::No);
                continue;
            }
            const int32 Direction = Available[Random.RandRange(0, Available.Num() - 1)];
            const int32 Next = Neighbor(Candidate, Cell, Direction);
            OpenPassage(Candidate, Cell, Next, Direction);
            Visited[Next] = true;
            Stack.Add(Next);
        }
        // 순환 통로가 지름길을 만들 수 있으므로 추가 후의 최단 경로로 후보를 평가한다.
        for (int32 Cell = 0; Cell < Candidate.Passages.Num(); ++Cell)
        {
            for (int32 Direction = 0; Direction < 2; ++Direction)
            {
                const int32 Next = Neighbor(Candidate, Cell, Direction);
                if (Next != INDEX_NONE && !Candidate.IsOpen(Cell, Direction)
                    && Random.FRand() < FMath::Clamp(LoopChance, 0.f, 1.f))
                {
                    OpenPassage(Candidate, Cell, Next, Direction);
                }
            }
        }
        const int32 Length = FindPath(Candidate, Start, Candidate.Index(Columns - 1, Rows / 2)).Num();
        if (Length > BestLength)
        {
            BestLength = Length;
            OutGrid = MoveTemp(Candidate);
        }
        if (BestLength >= MinimumSolutionCells) break;
    }
    return OutGrid.IsValid();
}
