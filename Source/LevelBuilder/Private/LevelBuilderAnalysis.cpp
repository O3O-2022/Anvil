// Level Builder

#include "LevelBuilderAnalysis.h"

#include "IImageWrapper.h"
#include "IImageWrapperModule.h"
#include "LevelBuilderInstance.h"
#include "LevelBuilderSettings.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"

namespace LBCheck
{
	constexpr int32 Directions = 16;

	/** 도형이 덮는 칸들에 대해 `Fn(인덱스)`. 돌려 놓은 사각형이라 둘러싼 상자를 훑고 칸 가운데를 도형 좌표로 되돌려 본다. */
	template <typename TFn>
	void ForEachCovered(const FLBReport& R, const FLBShape& Shape, TFn&& Fn)
	{
		const double Rad = FMath::DegreesToRadians(Shape.Yaw);
		const double C = FMath::Cos(Rad);
		const double S = FMath::Sin(Rad);
		// 칸보다 얇은 것(0.4m 벽)은 칸 가운데 사이로 빠져 통째로 사라졌다 — 적어도 한 칸은 덮게 한다.
		const double MinHalf = R.Cell * 0.51;
		const double Hx = FMath::Max(Shape.Size.X * 0.5, MinHalf);
		const double Hy = FMath::Max(Shape.Size.Y * 0.5, MinHalf);
		const double Ex = FMath::Abs(Hx * C) + FMath::Abs(Hy * S);
		const double Ey = FMath::Abs(Hx * S) + FMath::Abs(Hy * C);
		const FIntPoint Min = R.ToCell(Shape.Center - FVector2D(Ex, Ey));
		const FIntPoint Max = R.ToCell(Shape.Center + FVector2D(Ex, Ey));
		for (int32 Y = FMath::Max(0, Min.Y); Y <= FMath::Min(R.H - 1, Max.Y); ++Y)
		{
			for (int32 X = FMath::Max(0, Min.X); X <= FMath::Min(R.W - 1, Max.X); ++X)
			{
				const FVector2D D = R.ToWorld(X, Y) - Shape.Center;
				const double Lx = D.X * C + D.Y * S;
				const double Ly = -D.X * S + D.Y * C;
				if (FMath::Abs(Lx) <= Hx && FMath::Abs(Ly) <= Hy)
				{
					Fn(R.Index(X, Y));
				}
			}
		}
	}

	/**
	 * 도형이 덮는 칸마다 `Fn(인덱스, 덮은 비율)` — 칸 하나를 8 × 8 점으로 나눠 센다. 큰 맵(칸 26m)에서 `ForEachCovered`처럼 "조금이라도 걸치면 한 칸"으로
	 * 세면 0.2m 벽 하나가 26m 칸을 통째로 막아서, 집 다섯 채 마을이 한 덩어리 벽이 됐다(Borderland 거점 일곱이 "걸어서 못 간다").
	 */
	template <typename TFn>
	void ForEachFraction(const FLBReport& R, const FLBShape& Shape, TFn&& Fn)
	{
		constexpr int32 Sub = 8;
		const double Rad = FMath::DegreesToRadians(Shape.Yaw);
		const double C = FMath::Cos(Rad);
		const double S = FMath::Sin(Rad);
		const double Hx = Shape.Size.X * 0.5;
		const double Hy = Shape.Size.Y * 0.5;
		const double Ex = FMath::Abs(Hx * C) + FMath::Abs(Hy * S);
		const double Ey = FMath::Abs(Hx * S) + FMath::Abs(Hy * C);
		const FIntPoint Min = R.ToCell(Shape.Center - FVector2D(Ex, Ey));
		const FIntPoint Max = R.ToCell(Shape.Center + FVector2D(Ex, Ey));
		for (int32 Y = FMath::Max(0, Min.Y); Y <= FMath::Min(R.H - 1, Max.Y); ++Y)
		{
			for (int32 X = FMath::Max(0, Min.X); X <= FMath::Min(R.W - 1, Max.X); ++X)
			{
				int32 Inside = 0;
				for (int32 Sy = 0; Sy < Sub; ++Sy)
				{
					for (int32 Sx = 0; Sx < Sub; ++Sx)
					{
						const FVector2D P = R.Origin + FVector2D((X + (Sx + 0.5) / Sub) * R.Cell, (Y + (Sy + 0.5) / Sub) * R.Cell);
						const FVector2D D = P - Shape.Center;
						Inside += FMath::Abs(D.X * C + D.Y * S) <= Hx && FMath::Abs(-D.X * S + D.Y * C) <= Hy ? 1 : 0;
					}
				}
				if (Inside > 0)
				{
					Fn(R.Index(X, Y), static_cast<float>(Inside) / (Sub * Sub));
				}
			}
		}
	}

	/** 막힌 칸이면 가까운 걸을 수 있는 칸으로(최대 `MaxRing` 칸). 본진 · 거점 한가운데에 물건이 있어도 잴 수 있게. */
	int32 NearestWalkable(const FLBReport& R, FIntPoint P, int32 MaxRing)
	{
		for (int32 Ring = 0; Ring <= MaxRing; ++Ring)
		{
			for (int32 Dy = -Ring; Dy <= Ring; ++Dy)
			{
				for (int32 Dx = -Ring; Dx <= Ring; ++Dx)
				{
					if (FMath::Max(FMath::Abs(Dx), FMath::Abs(Dy)) != Ring)
					{
						continue;
					}
					const int32 X = P.X + Dx;
					const int32 Y = P.Y + Dy;
					if (R.InBounds(X, Y) && R.Walkable[R.Index(X, Y)])
					{
						return R.Index(X, Y);
					}
				}
			}
		}
		return INDEX_NONE;
	}

	/** 여러 출발 칸에서 걸은 거리(미터). 8방향, 대각은 √2. 모서리를 자르지 않는다(대각 이동은 양옆이 다 열려 있어야). */
	TArray<float> Dijkstra(const FLBReport& R, const TArray<int32>& Sources)
	{
		TArray<float> Dist;
		Dist.Init(-1.f, R.W * R.H);
		struct FNode { float D; int32 I; bool operator<(const FNode& O) const { return D < O.D; } };
		TArray<FNode> Heap;
		for (const int32 S : Sources)
		{
			if (S != INDEX_NONE)
			{
				Dist[S] = 0.f;
				Heap.HeapPush(FNode{ 0.f, S });
			}
		}
		const int32 Dx[8] = { 1, -1, 0, 0, 1, 1, -1, -1 };
		const int32 Dy[8] = { 0, 0, 1, -1, 1, -1, 1, -1 };
		const float Step = static_cast<float>(R.Cell);
		while (Heap.Num() > 0)
		{
			FNode Node;
			Heap.HeapPop(Node);
			if (Node.D > Dist[Node.I] + KINDA_SMALL_NUMBER)
			{
				continue;
			}
			const int32 X = Node.I % R.W;
			const int32 Y = Node.I / R.W;
			for (int32 K = 0; K < 8; ++K)
			{
				const int32 Nx = X + Dx[K];
				const int32 Ny = Y + Dy[K];
				if (!R.InBounds(Nx, Ny) || !R.Walkable[R.Index(Nx, Ny)])
				{
					continue;
				}
				if (K >= 4 && (!R.Walkable[R.Index(Nx, Y)] || !R.Walkable[R.Index(X, Ny)]))
				{
					continue;
				}
				const float Nd = Node.D + (K >= 4 ? Step * UE_SQRT_2 : Step);
				const int32 Ni = R.Index(Nx, Ny);
				if (Dist[Ni] < 0.f || Nd < Dist[Ni])
				{
					Dist[Ni] = Nd;
					Heap.HeapPush(FNode{ Nd, Ni });
				}
			}
		}
		return Dist;
	}

	/**
	 * 선 눈높이 직선이 막히기 전까지 몇 미터 가나 — 벽 · 숲(가림이 쌓여 1) · 언덕(거기 선 사람의 눈이 앞의 가장 높은 땅 뒤로 숨으면).
	 * 언덕 너머 비탈이 다시 보여도 거기서 끝낸다 — 벽과 같은 뜻("끊기지 않고 이어진 시선")이라 저격 띠를 잴 때 섞이지 않는다.
	 */
	double Ray(const FLBReport& R, const FVector2D& From, const FVector2D& Dir, double MaxLen, FVector2D& OutEnd)
	{
		const double Step = R.Cell * 0.5;
		double Len = 0.0;
		OutEnd = From;
		const bool bTerrain = R.Terrain.Num() > 0;
		const bool bForest = R.ForestSigma.Num() > 0;
		const FIntPoint Start = R.ToCell(From);
		const double Eye = (bTerrain && R.InBounds(Start.X, Start.Y) ? R.Terrain[R.Index(Start.X, Start.Y)] : 0.0) + R.EyeHeight;
		double Horizon = -UE_BIG_NUMBER;
		double Tau = 0.0;
		while (Len < MaxLen)
		{
			const double D = Len + Step;
			const FVector2D P = From + Dir * D;
			const FIntPoint C = R.ToCell(P);
			if (!R.InBounds(C.X, C.Y) || R.StandBlock[R.Index(C.X, C.Y)])
			{
				break;
			}
			const int32 I = R.Index(C.X, C.Y);
			if (bForest)
			{
				Tau += R.ForestSigma[I] * Step;
				if (Tau >= 1.0)
				{
					break;
				}
			}
			if (bTerrain)
			{
				const double Ground = R.Terrain[I];
				if ((Ground + R.EyeHeight - Eye) / D < Horizon)
				{
					break;
				}
				Horizon = FMath::Max(Horizon, (Ground - Eye) / D);
			}
			Len = D;
			OutEnd = P;
		}
		return Len;
	}

	FColor TeamColor(int32 Team)
	{
		static const FColor Colors[] = { FColor(60, 130, 255), FColor(235, 80, 60), FColor(80, 205, 95), FColor(240, 210, 60), FColor(190, 110, 240) };
		return Colors[FMath::Clamp(Team, 0, 4)];
	}
}

FIntPoint FLBReport::ToCell(const FVector2D& World) const
{
	return FIntPoint(FMath::FloorToInt((World.X - Origin.X) / Cell), FMath::FloorToInt((World.Y - Origin.Y) / Cell));
}

FVector2D FLBReport::ToWorld(int32 X, int32 Y) const
{
	return Origin + FVector2D((X + 0.5) * Cell, (Y + 0.5) * Cell);
}

FLBReport FLevelBuilderAnalysis::Run(const FLBLevelSpec& Spec, const TArray<FString>& ParseErrors, const FLBTerrainOverlay* Overlay)
{
	const ULevelBuilderSettings* Settings = GetDefault<ULevelBuilderSettings>();
	FLBReport R;
	R.LevelName = Spec.Name;
	R.Errors = ParseErrors;
	// 큰 맵은 칸을 키운다 — 300×300을 넘으면 시야선 계산이 초 단위가 된다.
	R.Cell = FMath::Max<double>(Settings->CellSize, FMath::Max(Spec.Size.X, Spec.Size.Y) / 300.0);
	R.W = FMath::Max(1, FMath::CeilToInt(Spec.Size.X / R.Cell));
	R.H = FMath::Max(1, FMath::CeilToInt(Spec.Size.Y / R.Cell));
	R.Origin = -Spec.Size * 0.5;
	const int32 N = R.W * R.H;
	R.Height.Init(0.f, N);
	R.StandBlock.Init(0, N);
	TArray<uint8> WalkBlock;
	WalkBlock.Init(0, N);
	TArray<uint8> CrouchBlock;
	CrouchBlock.Init(0, N);

	const double Step = Settings->StepHeight;
	const double Eye = Settings->EyeHeight;
	const double Crouch = Settings->CrouchEyeHeight;
	R.EyeHeight = Eye;
	/**
	 * **굵은 칸**(큰 맵 — 칸이 사람 다섯 배 넘게) — 걸음은 칸의 반을 넘게 덮는 것만 막는다. 칸보다 짧은 벽(집 벽 · 담)은 문 · 모퉁이로 돌아가니
	 * 칸을 막으면 거짓말이다. 대신 칸 셋보다 긴 벽(둑 · 울타리)은 걸치기만 해도 막는다 — 그것은 정말 돌아가야 하는 선이다.
	 */
	const bool bCoarse = R.Cell > Settings->AgentRadius * 5.0;
	TArray<float> WalkCover;
	if (bCoarse)
	{
		WalkCover.Init(0.f, N);
	}
	for (const FLBShape& Shape : Spec.Shapes)
	{
		if (!Shape.IsGeometry())
		{
			continue;
		}
		const bool bGround = Shape.Z <= Step;
		const bool bWalk = bGround && Shape.Top() > Step;
		const bool bStand = Shape.Z <= Eye && Shape.Top() >= Eye;
		const bool bCrouch = Shape.Z <= Crouch && Shape.Top() >= Crouch;
		const bool bLongBarrier = bCoarse && FMath::Max(Shape.Size.X, Shape.Size.Y) >= R.Cell * 3.0;
		LBCheck::ForEachCovered(R, Shape, [&](int32 I)
		{
			if (bGround)
			{
				R.Height[I] = FMath::Max(R.Height[I], static_cast<float>(Shape.Top()));
			}
			WalkBlock[I] |= bWalk && (!bCoarse || bLongBarrier) ? 1 : 0;
			R.StandBlock[I] |= bStand ? 1 : 0;
			CrouchBlock[I] |= bCrouch ? 1 : 0;
		});
		if (bCoarse && bWalk && !bLongBarrier)
		{
			LBCheck::ForEachFraction(R, Shape, [&](int32 I, float Fraction) { WalkCover[I] += Fraction; });
		}
	}
	for (int32 I = 0; I < WalkCover.Num(); ++I)
	{
		WalkBlock[I] |= WalkCover[I] >= 0.5f ? 1 : 0;
	}

	// ---- 지형 — 칸 가운데 높이(정점 표를 겹선형으로).
	{
		int32 NX = 0, NY = 0;
		TArray<float> Heights = ALevelBuilderInstance::ComputeTerrainHeights(Spec, NX, NY);
		// 편집기 덧칠(붓 · 길 맞춤) — 스펙만 보면 붓으로 올린 언덕이 시야를 가리는 것을 몰랐다. 평지(`height(0)`)는 바탕 표가 비어 0 바탕을 깐다(인스턴스도 덧칠이 있으면 그렇게 짓는다)
		if (Heights.Num() == 0 && Overlay && Overlay->HasHeights() && Spec.bTerrain && Spec.TerrainCell > 0.0)
		{
			NX = FMath::Max(2, FMath::CeilToInt(Spec.Size.X / Spec.TerrainCell) + 1);
			NY = FMath::Max(2, FMath::CeilToInt(Spec.Size.Y / Spec.TerrainCell) + 1);
			Heights.SetNumZeroed(NX * NY);
		}
		if (Overlay && Overlay->HasHeights() && Overlay->NX == NX && Overlay->NY == NY && Heights.Num() == NX * NY)
		{
			for (int32 I = 0; I < Heights.Num(); ++I)
			{
				Heights[I] += Overlay->HeightCm[I];
			}
		}
		if (Heights.Num() > 0)
		{
			R.Terrain.SetNumUninitialized(N);
			for (int32 Y = 0; Y < R.H; ++Y)
			{
				for (int32 X = 0; X < R.W; ++X)
				{
					const FVector2D P = R.ToWorld(X, Y);
					const double Fx = FMath::Clamp((P.X + Spec.Size.X * 0.5) / Spec.TerrainCell, 0.0, NX - 1.001);
					const double Fy = FMath::Clamp((P.Y + Spec.Size.Y * 0.5) / Spec.TerrainCell, 0.0, NY - 1.001);
					const int32 X0 = FMath::FloorToInt(Fx);
					const int32 Y0 = FMath::FloorToInt(Fy);
					const float Ax = static_cast<float>(Fx - X0);
					const float Ay = static_cast<float>(Fy - Y0);
					const float H = FMath::Lerp(FMath::Lerp(Heights[Y0 * NX + X0], Heights[Y0 * NX + X0 + 1], Ax),
						FMath::Lerp(Heights[(Y0 + 1) * NX + X0], Heights[(Y0 + 1) * NX + X0 + 1], Ax), Ay);
					R.Terrain[R.Index(X, Y)] = H / 100.f;
				}
			}
		}
	}

	/**
	 * ---- 숲 — 구역마다 헥타르당 나무 · 바닥 수 × 한 그루가 눈높이에서 가리는 폭(`ForestTreeSightWidth` × treescale · `ForestUndergrowthSightWidth`)으로
	 * "시선 한 줄이 1m마다 가려질 확률"을 낸다. 삼림(260그루 · 빈터 20%)은 평균 23m, Borderland(150 · 30% · 1.4배)는 32m에서 시선이 끝난다 —
	 * 스펙이 뜻한 숲 안 교전 거리(20~60m)다. 엄폐는 `CoverReach` 원 안에 나무 · 바닥이 하나라도 있을 확률.
	 */
	for (const FLBShape& Shape : Spec.Shapes)
	{
		if (Shape.Kind != ELBShapeKind::Forest)
		{
			continue;
		}
		const FString* DensityText = Shape.Props.Find(TEXT("density"));
		const FString* GapsText = Shape.Props.Find(TEXT("gaps"));
		const FString* RatioText = Shape.Props.Find(TEXT("undergrowth_ratio"));
		const FString* TreeScaleText = Shape.Props.Find(TEXT("treescale"));
		const double Density = DensityText ? FMath::Max(1.0, FCString::Atod(**DensityText)) : Settings->ForestDensity;
		const double Gaps = GapsText ? FMath::Clamp(FCString::Atod(**GapsText), 0.0, 0.9) : 0.2;
		const double Ratio = RatioText ? FMath::Max(0.0, FCString::Atod(**RatioText)) : Settings->ForestUndergrowthRatio;
		const double TreeScale = TreeScaleText ? FMath::Clamp(FCString::Atod(**TreeScaleText), 0.3, 3.0) : 1.0;
		const double TreesPerM2 = Density * (1.0 - Gaps) / 10000.0;
		const float Sigma = static_cast<float>(TreesPerM2 * (Settings->ForestTreeSightWidth * TreeScale + Settings->ForestUndergrowthSightWidth * Ratio));
		const float Cover = static_cast<float>(1.0 - FMath::Exp(-TreesPerM2 * (1.0 + Ratio) * UE_DOUBLE_PI * FMath::Square(Settings->CoverReach)));
		if (R.ForestSigma.Num() == 0)
		{
			R.ForestSigma.Init(0.f, N);
			R.ForestCover.Init(0.f, N);
		}
		LBCheck::ForEachCovered(R, Shape, [&](int32 I)
		{
			R.ForestSigma[I] = FMath::Max(R.ForestSigma[I], Sigma);
			R.ForestCover[I] = FMath::Max(R.ForestCover[I], Cover);
		});
	}

	// 사람 반지름만큼 벽을 두껍게 친다 — 캡슐이 못 지나가는 틈을 길로 세면 거리가 거짓말을 한다. 굵은 칸은 안 친다(0.4m를 26m 칸 하나로 부풀리면 마을이 막힌다).
	R.Walkable.Init(1, N);
	const int32 Inflate = bCoarse ? 0 : FMath::CeilToInt(Settings->AgentRadius / R.Cell);
	for (int32 Y = 0; Y < R.H; ++Y)
	{
		for (int32 X = 0; X < R.W; ++X)
		{
			if (!WalkBlock[R.Index(X, Y)])
			{
				continue;
			}
			for (int32 Dy = -Inflate; Dy <= Inflate; ++Dy)
			{
				for (int32 Dx = -Inflate; Dx <= Inflate; ++Dx)
				{
					if (Dx * Dx + Dy * Dy <= Inflate * Inflate && R.InBounds(X + Dx, Y + Dy))
					{
						R.Walkable[R.Index(X + Dx, Y + Dy)] = 0;
					}
				}
			}
		}
	}

	// 엄폐 곁 — 앉은 눈을 가리는 칸에서 `CoverReach` 안.
	R.Covered.Init(0, N);
	const int32 Reach = FMath::CeilToInt(Settings->CoverReach / R.Cell);
	for (int32 Y = 0; Y < R.H; ++Y)
	{
		for (int32 X = 0; X < R.W; ++X)
		{
			if (!CrouchBlock[R.Index(X, Y)])
			{
				continue;
			}
			for (int32 Dy = -Reach; Dy <= Reach; ++Dy)
			{
				for (int32 Dx = -Reach; Dx <= Reach; ++Dx)
				{
					if (Dx * Dx + Dy * Dy <= Reach * Reach && R.InBounds(X + Dx, Y + Dy))
					{
						R.Covered[R.Index(X + Dx, Y + Dy)] = 1;
					}
				}
			}
		}
	}

	// 본진 · 거점.
	TMap<int32, TArray<int32>> SourcesByTeam;
	for (const FLBShape& Shape : Spec.Shapes)
	{
		if (Shape.Kind != ELBShapeKind::Actor)
		{
			continue;
		}
		if (Shape.ActorKind == TEXT("Base"))
		{
			R.BasePos.Add(Shape.Center);
			R.BaseTeam.Add(Shape.Team);
			const int32 Cell = LBCheck::NearestWalkable(R, R.ToCell(Shape.Center), FMath::CeilToInt(5.0 / R.Cell));
			if (Cell == INDEX_NONE)
			{
				R.Errors.Add(FString::Printf(TEXT("%d째 줄: 본진(팀 %d) 둘레 5m가 전부 막혀 있다"), Shape.Line, Shape.Team));
			}
			SourcesByTeam.FindOrAdd(Shape.Team).Add(Cell);
		}
		else if (Shape.ActorKind == TEXT("Objective"))
		{
			R.ObjectiveNames.Add(Shape.Name.IsEmpty() ? FString::Printf(TEXT("#%d"), R.ObjectiveNames.Num() + 1) : Shape.Name);
			R.ObjectivePos.Add(Shape.Center);
			R.ObjectiveRadius.Add(Shape.Radius);
		}
	}
	SourcesByTeam.GetKeys(R.Teams);
	R.Teams.Sort();
	if (R.Teams.Num() < 2)
	{
		R.Warnings.Add(FString::Printf(TEXT("본진이 %d팀뿐이다 — 팀 간 비교를 못 한다"), R.Teams.Num()));
	}
	for (const int32 Team : R.Teams)
	{
		R.TeamDistance.Add(LBCheck::Dijkstra(R, SourcesByTeam[Team]));
	}

	/**
	 * **보병 구역** — 스펙에 `NavZone`이 있으면 비율(트인 곳 · 엄폐 · 저격 띠)과 가장 긴 시야선은 그 안에서만 잰다. 제병협동 맵(8km)은 들판이 트인 것이
	 * 뜻이라(전차 · 항공기의 자리) 맵 전체로 재면 늘 "트인 곳 98%"라 경고가 소음이 된다 — 보병이 걷는 곳(마을 · 거점 · 본진)이 잴 곳이다.
	 */
	TArray<uint8> Zone;
	for (const FLBShape& Shape : Spec.Shapes)
	{
		if (Shape.Kind == ELBShapeKind::NavZone)
		{
			if (Zone.Num() == 0)
			{
				Zone.Init(0, N);
			}
			LBCheck::ForEachCovered(R, Shape, [&Zone](int32 I) { Zone[I] = 1; });
		}
	}
	R.bZoned = Zone.Num() > 0;

	// 시야선 — 큰 맵은 두 칸에 하나만 재고 옆 칸에 나눠 준다.
	R.Exposure.Init(0, N);
	R.MaxSight.Init(0.f, N);
	const int32 Stride = N > 40000 ? 2 : 1;
	const double MaxLen = Spec.Size.Size();
	for (int32 Y = 0; Y < R.H; Y += Stride)
	{
		for (int32 X = 0; X < R.W; X += Stride)
		{
			if (!R.Walkable[R.Index(X, Y)])
			{
				continue;
			}
			const FVector2D From = R.ToWorld(X, Y);
			uint8 Long = 0;
			double CellMax = 0.0;
			for (int32 D = 0; D < LBCheck::Directions; ++D)
			{
				const double A = 2.0 * UE_DOUBLE_PI * D / LBCheck::Directions;
				FVector2D End;
				const double Len = LBCheck::Ray(R, From, FVector2D(FMath::Cos(A), FMath::Sin(A)), MaxLen, End);
				Long += Len >= Settings->LongSight ? 1 : 0;
				CellMax = FMath::Max(CellMax, Len);
				if (Len > R.LongestSight && (!R.bZoned || Zone[R.Index(X, Y)]))
				{
					R.LongestSight = Len;
					R.LongestFrom = From;
					R.LongestTo = End;
				}
			}
			for (int32 Sy = 0; Sy < Stride; ++Sy)
			{
				for (int32 Sx = 0; Sx < Stride; ++Sx)
				{
					if (R.InBounds(X + Sx, Y + Sy))
					{
						R.Exposure[R.Index(X + Sx, Y + Sy)] = Long;
						R.MaxSight[R.Index(X + Sx, Y + Sy)] = static_cast<float>(CellMax);
					}
				}
			}
		}
	}

	// 비율 — 걸을 수 있는 곳은 맵 전체, 나머지는 보병 구역(있으면) 안에서.
	int32 Walk = 0, Counted = 0, Exposed = 0, Lane = 0;
	double CoveredCount = 0.0;
	R.LongLaneThreshold = Settings->WarnLongestSight;
	for (int32 I = 0; I < N; ++I)
	{
		if (!R.Walkable[I])
		{
			continue;
		}
		++Walk;
		if (R.bZoned && !Zone[I])
		{
			continue;
		}
		++Counted;
		CoveredCount += R.Covered[I] ? 1.0 : (R.ForestCover.Num() > 0 ? R.ForestCover[I] : 0.0);
		Exposed += R.Exposure[I] >= 6 ? 1 : 0;
		Lane += R.MaxSight[I] > Settings->WarnLongestSight ? 1 : 0;
	}
	R.LongLanePercent = 100.0 * Lane / FMath::Max(1, Counted);
	R.WalkablePercent = 100.0 * Walk / FMath::Max(1, N);
	R.CoveredPercent = 100.0 * CoveredCount / FMath::Max(1, Counted);
	R.ExposedPercent = 100.0 * Exposed / FMath::Max(1, Counted);

	// 거점마다 팀별 거리 · 트인 정도.
	for (int32 O = 0; O < R.ObjectivePos.Num(); ++O)
	{
		const int32 Cell = LBCheck::NearestWalkable(R, R.ToCell(R.ObjectivePos[O]), FMath::CeilToInt(5.0 / R.Cell));
		TArray<double>& Row = R.ObjectiveDistance.AddDefaulted_GetRef();
		for (int32 T = 0; T < R.Teams.Num(); ++T)
		{
			const double D = Cell == INDEX_NONE ? -1.0 : R.TeamDistance[T][Cell];
			Row.Add(D);
			if (D < 0.0)
			{
				R.Errors.Add(FString::Printf(TEXT("거점 %s: 팀 %d 본진에서 걸어서 못 간다"), *R.ObjectiveNames[O], R.Teams[T]));
			}
		}
		double Sum = 0.0;
		int32 Count = 0;
		const int32 Rad = FMath::CeilToInt(R.ObjectiveRadius[O] / R.Cell);
		const FIntPoint C = R.ToCell(R.ObjectivePos[O]);
		for (int32 Dy = -Rad; Dy <= Rad; ++Dy)
		{
			for (int32 Dx = -Rad; Dx <= Rad; ++Dx)
			{
				if (Dx * Dx + Dy * Dy <= Rad * Rad && R.InBounds(C.X + Dx, C.Y + Dy) && R.Walkable[R.Index(C.X + Dx, C.Y + Dy)])
				{
					Sum += R.Exposure[R.Index(C.X + Dx, C.Y + Dy)];
					++Count;
				}
			}
		}
		R.ObjectiveExposure.Add(Count > 0 ? Sum / Count : 0.0);
	}

	// 공정성 — 팀마다 거점 거리를 가까운 순으로 늘어놓고 같은 순번끼리.
	if (R.Teams.Num() >= 2 && R.ObjectivePos.Num() > 0)
	{
		TArray<TArray<double>> Sorted;
		for (int32 T = 0; T < R.Teams.Num(); ++T)
		{
			TArray<double>& List = Sorted.AddDefaulted_GetRef();
			for (const TArray<double>& Row : R.ObjectiveDistance)
			{
				List.Add(Row[T]);
			}
			List.Sort();
		}
		for (int32 K = 0; K < R.ObjectivePos.Num(); ++K)
		{
			double Lo = TNumericLimits<double>::Max(), Hi = 0.0;
			for (const TArray<double>& List : Sorted)
			{
				Lo = FMath::Min(Lo, List[K]);
				Hi = FMath::Max(Hi, List[K]);
			}
			if (Lo >= 0.0 && Hi > 1.0)
			{
				R.TeamImbalancePercent = FMath::Max(R.TeamImbalancePercent, 100.0 * (Hi - Lo) / Hi);
			}
		}
	}

	// 본진끼리 보이나(선 눈).
	for (int32 A = 0; A < R.BasePos.Num(); ++A)
	{
		for (int32 B = A + 1; B < R.BasePos.Num(); ++B)
		{
			if (R.BaseTeam[A] == R.BaseTeam[B])
			{
				continue;
			}
			const FVector2D Delta = R.BasePos[B] - R.BasePos[A];
			FVector2D End;
			if (LBCheck::Ray(R, R.BasePos[A], Delta.GetSafeNormal(), Delta.Size(), End) >= Delta.Size() - R.Cell)
			{
				R.bBasesSeeEachOther = true;
			}
		}
	}

	// 경고.
	if (R.LongestSight > Settings->WarnLongestSight)
	{
		R.Warnings.Add(FString::Printf(TEXT("가장 긴 시야선 %.0fm (문턱 %.0fm), 그보다 긴 줄이 지나는 곳 %.0f%% — 저격 띠. 그림의 자홍 빗금이 띠의 넓이다. 한 줄이 아니라 띠라서 기둥 하나로는 옆으로 비켜 간다 — 띠를 가로지르는 벽 · 높은 엄폐"),
			R.LongestSight, Settings->WarnLongestSight, R.LongLanePercent));
	}
	if (R.ExposedPercent > Settings->WarnExposedPercent)
	{
		R.Warnings.Add(FString::Printf(TEXT("트인 곳 %.0f%% (문턱 %.0f%%) — 16방향 중 6방향 넘게 %.0fm 넘게 보이는 칸. 그림의 빨간 곳"),
			R.ExposedPercent, Settings->WarnExposedPercent, Settings->LongSight));
	}
	if (R.CoveredPercent < Settings->WarnMinCoverPercent)
	{
		R.Warnings.Add(FString::Printf(TEXT("엄폐가 %.0fm 안에 있는 곳 %.0f%% (문턱 %.0f%%) — 교전 중에 기댈 곳이 모자라다"),
			Settings->CoverReach, R.CoveredPercent, Settings->WarnMinCoverPercent));
	}
	if (R.TeamImbalancePercent > Settings->WarnTeamImbalancePercent)
	{
		R.Warnings.Add(FString::Printf(TEXT("팀 간 거점 거리 차이 %.0f%% (문턱 %.0f%%) — 한쪽이 먼저 닿는다"),
			R.TeamImbalancePercent, Settings->WarnTeamImbalancePercent));
	}
	if (R.bBasesSeeEachOther)
	{
		R.Warnings.Add(TEXT("본진끼리 서로 보인다 — 나오자마자 맞는다(스폰 킬). 사이에 높은 엄폐나 벽"));
	}

	/**
	 * **문 앞 막힘 · 계단 막힘**(203 — "문을 열면 벽이 있다 · 계단 위에 드럼통이 있어 못 올라간다"). 건물이 펼칠 때 비워 둔 칸(`Clear`)에 걸린 것:
	 * 문 앞뒤는 걸음 높이를 막는 모양(제 건물의 칸막이 · 계단도 — 문을 열면 벽이다) · 부딪히는 소품, 계단 복도는 남의 모양 · 부딪히는 소품(제 건물의
	 * 계단 · 바닥판은 계단 그 자체라 뺀다). 소품은 가운데 점으로 본다 — 크기는 메쉬라 스펙이 모른다. 판에서 저절로 놓는 잡동사니는 이 칸을 피한다.
	 */
	{
		TArray<FString> DoorHits;
		TArray<FString> StairHits;
		for (const FLBShape& Keep : Spec.Shapes)
		{
			// 가구 방(`Room`)은 잡동사니만 막는 칸이다 — 가구 · 칸막이가 거기 있는 것이 정상이다
			// 건물 발자국(`Footprint`)은 기초를 내릴 자리일 뿐 — 그 안의 벽 · 가구가 막힘이 아니다
			if (Keep.Kind != ELBShapeKind::Clear || Keep.ActorKind == TEXT("Room") || Keep.ActorKind == TEXT("Footprint"))
			{
				continue;
			}
			const bool bStair = Keep.ActorKind == TEXT("Stair");
			// 문은 문틀(양옆 벽 조각)에 안 닿게 폭을 조금 줄여 본다
			const double Shrink = bStair ? 0.0 : 0.1;
			const double Hx = Keep.Size.X * 0.5 - Shrink;
			const double Hy = Keep.Size.Y * 0.5 - Shrink;
			const double ZoneReach = FMath::Sqrt(Hx * Hx + Hy * Hy);
			auto InBox = [](const FLBShape& Box, const FVector2D& Point, double HalfX, double HalfY)
			{
				const FVector2D L = (Point - Box.Center).GetRotated(-Box.Yaw);
				return FMath::Abs(L.X) <= HalfX && FMath::Abs(L.Y) <= HalfY;
			};
			for (const FLBShape& Other : Spec.Shapes)
			{
				const bool bOwn = Other.Line == Keep.Line && Other.bMirrored == Keep.bMirrored;
				FString What;
				if (Other.Kind == ELBShapeKind::Prop)
				{
					const FLBPropMapping* Mapping = Settings->FindProp(Other.ActorKind);
					if ((Mapping && !Mapping->bCollision) || Other.Z < Keep.Z - 0.1 || Other.Z > Keep.Top() || !InBox(Keep, Other.Center, Hx, Hy))
					{
						continue;
					}
					What = FString::Printf(TEXT("소품 %s"), *Other.ActorKind.ToString());
				}
				else if (Other.IsGeometry() && !(bStair && bOwn))
				{
					// 걸음 높이를 막는 것만 — 바닥판 · 문 위 인방 · 윗층 바닥은 아니다. 계단 복도는 층 전부를 본다
					const double Over = bStair ? Keep.Size.Z : 2.0;
					if (Other.Z - Keep.Z >= Over || Other.Top() - Keep.Z <= Step)
					{
						continue;
					}
					const double OtherReach = FVector2D(Other.Size.X, Other.Size.Y).Size() * 0.5;
					if (FVector2D::Distance(Other.Center, Keep.Center) > ZoneReach + OtherReach)
					{
						continue;
					}
					bool bHit = false;
					for (double U = -Hx; U <= Hx + KINDA_SMALL_NUMBER && !bHit; U += 0.25)
					{
						for (double V = -Hy; V <= Hy + KINDA_SMALL_NUMBER && !bHit; V += 0.25)
						{
							const FVector2D Point = Keep.Center + FVector2D(U, V).GetRotated(Keep.Yaw);
							bHit = InBox(Other, Point, Other.Size.X * 0.5, Other.Size.Y * 0.5);
						}
					}
					if (!bHit)
					{
						continue;
					}
					What = bOwn ? FString(TEXT("제 건물의 벽 · 계단")) : FString::Printf(TEXT("%d째 줄의 모양"), Other.Line);
				}
				else
				{
					continue;
				}
				TArray<FString>& Hits = bStair ? StairHits : DoorHits;
				Hits.Add(FString::Printf(TEXT("%d째 줄 건물 (%.1f,%.1f) 높이 %.1fm — %s"), Keep.Line, Keep.Center.X, Keep.Center.Y, Keep.Z, *What));
			}
		}
		auto Summarize = [](const TArray<FString>& Hits)
		{
			TArray<FString> Shown(Hits.GetData(), FMath::Min(Hits.Num(), 6));
			return FString::Join(Shown, TEXT(" · ")) + (Hits.Num() > 6 ? FString::Printf(TEXT(" · 그 밖 %d곳"), Hits.Num() - 6) : FString());
		};
		if (DoorHits.Num() > 0)
		{
			R.Warnings.Add(FString::Printf(TEXT("문 앞 막힘 %d곳 — 문 앞뒤 1.2m에 걸음을 막는 것: %s"), DoorHits.Num(), *Summarize(DoorHits)));
		}
		if (StairHits.Num() > 0)
		{
			R.Warnings.Add(FString::Printf(TEXT("계단 막힘 %d곳 — 계단 복도에 놓인 것: %s"), StairHits.Num(), *Summarize(StairHits)));
		}
	}
	return R;
}

FString FLBReport::ToText() const
{
	FString Out;
	const FString Verdict = Errors.Num() > 0 ? FString::Printf(TEXT("오류 %d"), Errors.Num())
		: (Warnings.Num() > 0 ? FString::Printf(TEXT("경고 %d"), Warnings.Num()) : FString(TEXT("통과")));
	Out += FString::Printf(TEXT("[레벨 빌더 검사] %s — %s\n"), *LevelName, *Verdict);
	Out += FString::Printf(TEXT("  크기 %.0f×%.0fm · 칸 %.2fm · 걸을 수 있는 곳 %.0f%%\n"), W * Cell, H * Cell, Cell, WalkablePercent);
	Out += FString::Printf(TEXT("  가장 긴 시야선 %.1fm  (%.1f,%.1f) → (%.1f,%.1f) · %.0fm 넘는 줄이 지나는 곳 %.0f%%\n"),
		LongestSight, LongestFrom.X, LongestFrom.Y, LongestTo.X, LongestTo.Y, LongLaneThreshold, LongLanePercent);
	Out += FString::Printf(TEXT("  트인 곳 %.0f%% · 엄폐 곁 %.0f%% · 팀 간 거점 거리 차이 %.1f%% · 본진끼리 보임 %s%s\n"),
		ExposedPercent, CoveredPercent, TeamImbalancePercent, bBasesSeeEachOther ? TEXT("예") : TEXT("아니오"),
		bZoned ? TEXT("  (시야선 · 비율은 보병 구역 NavZone 안만)") : TEXT(""));
	if (ObjectiveNames.Num() > 0)
	{
		Out += TEXT("  거점까지 걸어서(m):");
		for (const int32 Team : Teams)
		{
			Out += FString::Printf(TEXT("  팀%d"), Team);
		}
		Out += TEXT("   트인 정도(0~16)\n");
		for (int32 O = 0; O < ObjectiveNames.Num(); ++O)
		{
			Out += FString::Printf(TEXT("    %-8s"), *ObjectiveNames[O]);
			for (const double D : ObjectiveDistance[O])
			{
				Out += D < 0.0 ? FString(TEXT("    —  ")) : FString::Printf(TEXT(" %6.1f"), D);
			}
			Out += FString::Printf(TEXT("   %.1f\n"), ObjectiveExposure[O]);
		}
	}
	for (const FString& Error : Errors)
	{
		Out += TEXT("  오류: ") + Error + TEXT("\n");
	}
	for (const FString& Warning : Warnings)
	{
		Out += TEXT("  경고: ") + Warning + TEXT("\n");
	}
	return Out;
}

bool FLBReport::SavePng(const FString& Path, const TArray<FLBMarker>& Markers) const
{
	if (W <= 0 || H <= 0)
	{
		return false;
	}
	const int32 P = FMath::Clamp(1024 / FMath::Max(W, H), 1, 8);
	const int32 IW = W * P;
	const int32 IH = H * P;
	TArray<FColor> Pixels;
	Pixels.SetNumUninitialized(IW * IH);
	auto Put = [&](int32 X, int32 Y, const FColor& C)
	{
		if (X >= 0 && Y >= 0 && X < IW && Y < IH)
		{
			Pixels[Y * IW + X] = C;
		}
	};
	for (int32 Y = 0; Y < IH; ++Y)
	{
		for (int32 X = 0; X < IW; ++X)
		{
			const int32 I = Index(X / P, Y / P);
			FColor C;
			if (!Walkable[I])
			{
				// 막힌 곳은 높이로 — 앉은 눈 아래(낮은 엄폐)는 밝게, 선 눈을 막는 것은 어둡게.
				const float Hgt = Height[I];
				C = StandBlock[I] ? FColor(60, 62, 68) : (Hgt >= 1.0f ? FColor(115, 118, 125) : (Hgt > 0.f ? FColor(160, 162, 168) : FColor(40, 40, 44)));
			}
			else
			{
				// 트인 정도: 초록(숨을 데 많음) → 노랑 → 빨강(사방에서 보임).
				const float T = FMath::Clamp(Exposure[I] / 8.f, 0.f, 1.f);
				const FLinearColor Lin = T < 0.5f
					? FMath::Lerp(FLinearColor(0.22f, 0.58f, 0.27f), FLinearColor(0.85f, 0.78f, 0.25f), T * 2.f)
					: FMath::Lerp(FLinearColor(0.85f, 0.78f, 0.25f), FLinearColor(0.82f, 0.24f, 0.2f), (T - 0.5f) * 2.f);
				C = Lin.ToFColor(false);
				// 엄폐가 먼 곳은 빗금으로 — 색만으로는 "트였다"와 "기댈 데가 없다"가 안 갈린다.
				if (!Covered[I] && ((X + Y) % 8) == 0)
				{
					C = FColor(C.R * 3 / 4, C.G * 3 / 4, C.B * 3 / 4);
				}
				// 저격 띠 — 문턱보다 긴 시야선이 지나는 칸에 반대 방향 빗금.
				if (LongLaneThreshold > 0.0 && MaxSight[I] > LongLaneThreshold && ((X - Y + 4096) % 5) == 0)
				{
					C = FColor(230, 60, 230);
				}
			}
			Pixels[Y * IW + X] = C;
		}
	}
	auto ToPix = [&](const FVector2D& World)
	{
		return FVector2D((World.X - Origin.X) / Cell * P, (World.Y - Origin.Y) / Cell * P);
	};
	auto Line = [&](const FVector2D& A, const FVector2D& B, const FColor& C, int32 Thick)
	{
		const FVector2D Pa = ToPix(A), Pb = ToPix(B);
		const int32 Steps = FMath::Max(1, FMath::CeilToInt((Pb - Pa).Size()));
		for (int32 S = 0; S <= Steps; ++S)
		{
			const FVector2D Q = FMath::Lerp(Pa, Pb, static_cast<double>(S) / Steps);
			for (int32 Dy = -Thick / 2; Dy <= Thick / 2; ++Dy)
			{
				for (int32 Dx = -Thick / 2; Dx <= Thick / 2; ++Dx)
				{
					Put(FMath::RoundToInt(Q.X) + Dx, FMath::RoundToInt(Q.Y) + Dy, C);
				}
			}
		}
	};
	auto Circle = [&](const FVector2D& Center, double RadiusM, const FColor& C, bool bFill)
	{
		const FVector2D Pc = ToPix(Center);
		const double Rp = FMath::Max(2.0, RadiusM / Cell * P);
		for (int32 Dy = -FMath::CeilToInt(Rp); Dy <= FMath::CeilToInt(Rp); ++Dy)
		{
			for (int32 Dx = -FMath::CeilToInt(Rp); Dx <= FMath::CeilToInt(Rp); ++Dx)
			{
				const double D = FMath::Sqrt(static_cast<double>(Dx * Dx + Dy * Dy));
				if (bFill ? D <= Rp : (D <= Rp && D >= Rp - 2.0))
				{
					Put(FMath::RoundToInt(Pc.X) + Dx, FMath::RoundToInt(Pc.Y) + Dy, C);
				}
			}
		}
	};

	// 본진 → 거점 최단 길(팀 색). 거리 값을 따라 내려간다.
	for (int32 T = 0; T < Teams.Num(); ++T)
	{
		const TArray<float>& Dist = TeamDistance[T];
		const FColor Color = LBCheck::TeamColor(Teams[T]);
		for (const FVector2D& Objective : ObjectivePos)
		{
			FIntPoint C = ToCell(Objective);
			if (!InBounds(C.X, C.Y) || Dist[Index(C.X, C.Y)] < 0.f)
			{
				continue;
			}
			for (int32 Guard = 0; Guard < W * H && Dist[Index(C.X, C.Y)] > 0.f; ++Guard)
			{
				FIntPoint Best = C;
				float BestD = Dist[Index(C.X, C.Y)];
				for (int32 Dy = -1; Dy <= 1; ++Dy)
				{
					for (int32 Dx = -1; Dx <= 1; ++Dx)
					{
						const int32 Nx = C.X + Dx, Ny = C.Y + Dy;
						if (InBounds(Nx, Ny) && Dist[Index(Nx, Ny)] >= 0.f && Dist[Index(Nx, Ny)] < BestD)
						{
							BestD = Dist[Index(Nx, Ny)];
							Best = FIntPoint(Nx, Ny);
						}
					}
				}
				if (Best == C)
				{
					break;
				}
				Line(ToWorld(C.X, C.Y), ToWorld(Best.X, Best.Y), Color, FMath::Max(1, P / 2));
				C = Best;
			}
		}
	}
	for (int32 O = 0; O < ObjectivePos.Num(); ++O)
	{
		Circle(ObjectivePos[O], ObjectiveRadius[O], FColor::White, false);
		Circle(ObjectivePos[O], Cell * 1.5, FColor::White, true);
	}
	for (int32 B = 0; B < BasePos.Num(); ++B)
	{
		Circle(BasePos[B], 1.5, LBCheck::TeamColor(BaseTeam[B]), true);
	}
	// 가장 긴 시야선(자홍).
	Line(LongestFrom, LongestTo, FColor(230, 60, 230), FMath::Max(1, P / 2));
	// 게임이 얹는 것(킬 자리 등) — 선을 먼저, 점을 위에.
	for (const FLBMarker& Marker : Markers)
	{
		if (Marker.bLine)
		{
			Line(Marker.From, Marker.Pos, Marker.LineColor, 1);
		}
	}
	for (const FLBMarker& Marker : Markers)
	{
		Circle(Marker.Pos, Marker.Radius, Marker.Color, true);
	}

	IImageWrapperModule& Wrappers = FModuleManager::LoadModuleChecked<IImageWrapperModule>(TEXT("ImageWrapper"));
	const TSharedPtr<IImageWrapper> Png = Wrappers.CreateImageWrapper(EImageFormat::PNG);
	if (!Png.IsValid() || !Png->SetRaw(Pixels.GetData(), Pixels.Num() * sizeof(FColor), IW, IH, ERGBFormat::BGRA, 8))
	{
		return false;
	}
	const TArray64<uint8>& Compressed = Png->GetCompressed();
	return FFileHelper::SaveArrayToFile(Compressed, *Path);
}

bool FLevelBuilderAnalysis::CheckSpecFile(const FString& SpecName, FLBReport& OutReport, FString& OutReportPath, FString& OutPngPath)
{
	FString Text, Path;
	if (!ALevelBuilderInstance::LoadSpecText(SpecName, Text, Path))
	{
		OutReport = FLBReport();
		OutReport.LevelName = SpecName;
		OutReport.Errors.Add(FString::Printf(TEXT("스펙 파일이 없다: %s"), *Path));
		return false;
	}
	FLBLevelSpec Spec;
	TArray<FString> ParseErrors;
	FLevelBuilderParser::Parse(Text, Spec, ParseErrors);
	if (Spec.Name.IsEmpty())
	{
		Spec.Name = FPaths::GetBaseFilename(Path);
	}
	OutReport = Run(Spec, ParseErrors);

	const ULevelBuilderSettings* Settings = GetDefault<ULevelBuilderSettings>();
	const FString Dir = FPaths::Combine(FPaths::ProjectDir(), Settings->ReportDirectory);
	const FString Base = FPaths::GetBaseFilename(Path);
	OutReportPath = FPaths::Combine(Dir, Base + TEXT("_check.txt"));
	OutPngPath = FPaths::Combine(Dir, Base + TEXT("_map.png"));
	FFileHelper::SaveStringToFile(OutReport.ToText(), *OutReportPath, FFileHelper::EEncodingOptions::ForceUTF8);
	OutReport.SavePng(OutPngPath);
	return OutReport.Errors.Num() == 0;
}
