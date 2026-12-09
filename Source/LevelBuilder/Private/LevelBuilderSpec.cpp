// Level Builder

#include "LevelBuilderSpec.h"

#include "LevelBuilderExterior.h"
#include "LevelBuilderFurnish.h"
#include "LevelBuilderStreets.h"

namespace LBParse
{
	/** 빈칸으로 가르되 괄호 · 따옴표 안은 안 가른다 — `size(4, 8)`처럼 사이를 띄워 써도 한 토막이다. */
	TArray<FString> Tokenize(const FString& Line)
	{
		TArray<FString> Out;
		FString Current;
		int32 Depth = 0;
		bool bQuote = false;
		for (const TCHAR Ch : Line)
		{
			if (Ch == TEXT('"'))
			{
				bQuote = !bQuote;
				continue;
			}
			if (!bQuote)
			{
				if (Ch == TEXT('('))
				{
					++Depth;
				}
				else if (Ch == TEXT(')'))
				{
					Depth = FMath::Max(0, Depth - 1);
				}
				else if (FChar::IsWhitespace(Ch) && Depth == 0)
				{
					if (!Current.IsEmpty())
					{
						Out.Add(Current);
						Current.Reset();
					}
					continue;
				}
			}
			Current.AppendChar(Ch);
		}
		if (!Current.IsEmpty())
		{
			Out.Add(Current);
		}
		return Out;
	}

	bool Numbers(const FString& Args, TArray<double>& Out)
	{
		TArray<FString> Parts;
		Args.ParseIntoArray(Parts, TEXT(","));
		Out.Reset();
		for (FString Part : Parts)
		{
			Part.TrimStartAndEndInline();
			if (!Part.IsNumeric() && !(Part.StartsWith(TEXT("-")) && Part.RightChop(1).IsNumeric()))
			{
				return false;
			}
			Out.Add(FCString::Atod(*Part));
		}
		return Out.Num() > 0;
	}

	/** `key(args)` → key, args. 괄호가 없으면 거짓. */
	bool SplitCall(const FString& Token, FString& OutKey, FString& OutArgs)
	{
		int32 Open = INDEX_NONE;
		if (!Token.FindChar(TEXT('('), Open) || !Token.EndsWith(TEXT(")")))
		{
			return false;
		}
		OutKey = Token.Left(Open).ToLower();
		OutArgs = Token.Mid(Open + 1, Token.Len() - Open - 2);
		return true;
	}

	FLBShape MirrorOf(const FLBShape& Shape, const FString& Mode)
	{
		FLBShape Out = Shape;
		Out.bMirrored = true;
		if (Mode == TEXT("x"))
		{
			Out.Center.X = -Shape.Center.X;
			Out.Yaw = 180.0 - Shape.Yaw;
			// 거울(반사)은 Roll만 뒤집는다 — Yaw를 180 − Yaw로 쓰는 셈(상자는 제자리 180° 돌림에 같다)이면 Pitch는 그대로 남는다
			Out.Roll = -Shape.Roll;
		}
		else if (Mode == TEXT("y"))
		{
			Out.Center.Y = -Shape.Center.Y;
			Out.Yaw = -Shape.Yaw;
			Out.Roll = -Shape.Roll;
		}
		else
		{
			Out.Center = -Shape.Center;
			Out.Yaw = Shape.Yaw + 180.0;
		}
		// 팀은 뒤집힌다(0 ↔ 1). 셋째 팀부터는 적어 준 대로 — 두 편 대칭을 셋 이상으로 넓히는 규칙은 없다.
		if (Shape.MirrorTeam != INDEX_NONE)
		{
			Out.Team = Shape.MirrorTeam;
		}
		else if (Shape.Team == 0 || Shape.Team == 1)
		{
			Out.Team = 1 - Shape.Team;
		}
		if (!Shape.Name.IsEmpty())
		{
			Out.Name = Shape.MirrorName.IsEmpty() ? Shape.Name + TEXT("2") : Shape.MirrorName;
		}
		return Out;
	}
}

namespace LBBuilding
{
	/** 건물 한 채의 약속. 길이는 미터. */
	struct FParams
	{
		int32 Floors = 2;
		double FloorHeight = 3.5;
		FString Doors = TEXT("s");
		bool bWindows = true;
		bool bRoof = true;
		/** 옥상으로 오르는 계단(맨 위층 → 지붕 구멍). 탑은 기본으로 켠다 — 옥상에 거치 무기를 두고 오를 길이 없었다. */
		bool bRoofAccess = false;
		/**
		 * 문 구멍에 다는 문(설정 `Kinds`의 `Door`) — `hinged` · `double` · `sliding` · `shutter` · `mixed`(방향마다 다르게) · `none`.
		 * 문짝 재질 `Wood` · `Metal` · `Glass`. 칸막이 문(방 사이)도 단다(`interiordoors=off`로 끈다).
		 */
		FString DoorType = TEXT("hinged");
		FString DoorMaterial = TEXT("Wood");
		bool bInteriorDoors = true;
		FName WallMaterial;
		FName FloorMaterial = TEXT("Wood");
		FName StairMaterial = TEXT("Metal");
		FName RoofMaterial = TEXT("Rock");
		/** 장식(창틀 · 창턱 · 띠 · 처마) — `trim=off`로 끈다. 재질: 틀은 `TrimMaterial`, 띠 · 처마 · 창턱은 `LedgeMaterial`. */
		bool bTrim = true;
		FName TrimMaterial = TEXT("Wood");
		FName LedgeMaterial = TEXT("Concrete");
		/** 실내 가구(`furnish=` — 종류는 `LevelBuilderFurnish.cpp`). 비우면 빈 방(예전 그대로). */
		FString Furnish;
		/**
		 * **천장**(`ceilmat=`, `none`이면 없음) — 윗층 바닥판 · 지붕 밑에 붙이는 얇은 판(부딪히지 않는 장식). 없을 때는 천장이 윗층 바닥 재질(나무 마루가
		 * 머리 위에 거꾸로)이거나 지붕 콘크리트의 검은 얼룩이 그대로 보였다(2026-12-04 `roomtour` 사진, 대기열 79 "건물 내부가 이상하다").
		 */
		// 콘크리트(매끈한 회색) — 회벽(`Plaster`)은 얼룩 무늬가 있어 머리 위에서는 검은 구멍처럼 보였다(공장 천장 사진)
		FName CeilingMaterial = TEXT("Concrete");
		/** 실내 천장 등의 빛(`lights=off` — 등 메쉬는 그대로 빛나고 점광만 없다, 대기열 82). 성능이 빠듯한 큰 맵 · 빛이 필요 없는 건물에. */
		bool bLights = true;
		/** 겉모습(경사 지붕 · 담 · 발코니 · 가게 앞 · 껍데기 층 · 필로티 — `LevelBuilderExterior.cpp`). 비우면 예전 상자 그대로. */
		LBExterior::FStyle Exterior;
	};

	constexpr double Wall = 0.3;
	constexpr double Slab = 0.25;
	constexpr double StepRise = 0.25;
	constexpr double StepRun = 0.3;
	constexpr double LaneWidth = 1.2;

	struct FOpening
	{
		double At = 0.0;
		double Width = 0.0;
		double Bottom = 0.0;
		double Top = 0.0;
	};

	/**
	 * **건물을 상자들로 펼친다.** 바깥벽(문 · 창 구멍), 층 바닥(계단 구멍), 계단(한 단 25cm — 병사 · AI가 그대로 오른다), 칸막이
	 * (문 있는), 지붕. 대칭 · 검사 · 내비메시가 새 규칙 없이 그대로 돈다 — 전부 기존 종류(벽 · 덩어리 · 판)라서.
	 *
	 * 계단은 **꺾어 오른다**(짝수 층은 동쪽으로, 홀수 층은 서쪽으로, 두 줄) — 같은 자리에 곧게 쌓으면 윗층 계단이 아랫층 계단
	 * 머리 위를 막아 올라오다 부딪혔다. 건물 북쪽 벽을 따라 두 줄 계단이 있고, 남쪽은 방이다.
	 */
	void Expand(const FLBShape& Root, const FParams& P, TArray<FLBShape>& Out, TArray<FString>& Warnings, const TArray<FLBShape>& Around)
	{
		const double W = Root.Size.X;
		const double D = Root.Size.Y;
		const double H = P.FloorHeight;
		const FRotator Rot(0.0, Root.Yaw, 0.0);
		const int32 FirstPiece = Out.Num();
		auto Emit = [&](ELBShapeKind Kind, double X, double Y, double SX, double SY, double Z, double SZ, FName Material)
		{
			if (SX < 0.05 || SY < 0.05 || SZ < 0.02)
			{
				return;
			}
			FLBShape Piece = Root;
			Piece.Kind = Kind;
			Piece.ActorKind = NAME_None;
			Piece.Name.Reset();
			Piece.Props.Reset();
			const FVector World = Rot.RotateVector(FVector(X, Y, 0.0));
			Piece.Center = Root.Center + FVector2D(World.X, World.Y);
			Piece.Size = FVector(SX, SY, SZ);
			Piece.Z = Root.Z + Z;
			Piece.Yaw = Root.Yaw;
			Piece.bHasYaw = true;
			Piece.Material = Material;
			Out.Add(Piece);
		};
		// 문 — 게임 액터(`Door`). 원점 = 구멍 바닥 가운데, 문의 +X가 `Face` 쪽(건물 기준 도).
		auto EmitDoor = [&](double X, double Y, double Z, double Face, const FString& Type, double WidthM)
		{
			if (Type.IsEmpty() || Type == TEXT("none"))
			{
				return;
			}
			FLBShape Door = Root;
			Door.Kind = ELBShapeKind::Actor;
			Door.ActorKind = TEXT("Door");
			Door.Name.Reset();
			Door.Props.Reset();
			const FVector World = Rot.RotateVector(FVector(X, Y, 0.0));
			Door.Center = Root.Center + FVector2D(World.X, World.Y);
			Door.Z = Root.Z + Z;
			Door.Yaw = Root.Yaw + Face;
			Door.bHasYaw = true;
			Door.Size = FVector(WidthM, Wall, 2.3);
			Door.Props.Add(TEXT("DoorType"), Type);
			Door.Props.Add(TEXT("DoorMaterial"), P.DoorMaterial);
			Door.Props.Add(TEXT("Width"), FString::SanitizeFloat(WidthM * 100.0));
			Door.Props.Add(TEXT("Height"), TEXT("230"));
			Door.Props.Add(TEXT("WallThickness"), FString::SanitizeFloat(Wall * 100.0));
			Out.Add(Door);
		};
		// `mixed`: 남 = 양여닫이(정문), 북 = 여닫이, 동 = 미닫이, 서 = 셔터 — 한 건물에서 네 종류를 다 본다.
		auto DoorFor = [&](TCHAR Side) -> FString
		{
			const FString Type = P.DoorType.ToLower();
			if (Type != TEXT("mixed"))
			{
				return Type == TEXT("hinged") ? TEXT("Hinged") : Type == TEXT("double") ? TEXT("Double") : Type == TEXT("sliding") ? TEXT("Sliding")
					: Type == TEXT("shutter") ? TEXT("Shutter") : FString();
			}
			return Side == TEXT('s') ? TEXT("Double") : Side == TEXT('n') ? TEXT("Hinged") : Side == TEXT('e') ? TEXT("Sliding") : TEXT("Shutter");
		};

		const int32 Steps = FMath::CeilToInt(H / StepRise);
		const double Rise = H / Steps;
		const double Run = Steps * StepRun;
		const double InnerW = W - 2.0 * Wall;
		const double InnerD = D - 2.0 * Wall;
		// 계단 두 줄 + 위아래 층계참(1.2m씩)이 들어가야 한다.
		const bool bWantStairs = P.Floors > 1 || (P.bRoofAccess && P.bRoof);
		const bool bStairs = bWantStairs && InnerW >= Run + 2.4 && InnerD >= 2.0 * LaneWidth + 1.5;
		int32 Floors = P.Floors;
		if (bWantStairs && !bStairs)
		{
			Warnings.Add(FString::Printf(TEXT("%d째 줄: 건물이 좁아 계단(%.1fm 길이 + 층계참)이 안 들어간다 — 1층 · 옥상 없이 세운다"), Root.Line, Run));
			Floors = 1;
		}
		// 옥상 계단 — 맨 위층에서 한 번 더 꺾어 지붕 구멍으로 나온다(아래층들과 같은 무늬라 같은 줄을 번갈아 쓴다).
		const bool bRoofStairs = bStairs && P.bRoofAccess && P.bRoof;
		const double X0 = -InnerW * 0.5 + 1.2;          // 서쪽 층계참 끝
		const double X1 = X0 + Run;                      // 동쪽 끝
		const double LaneA = InnerD * 0.5 - LaneWidth * 0.5;             // 북쪽 벽에 붙은 줄
		const double LaneB = LaneA - LaneWidth;                           // 그 남쪽 줄
		const double HallSouth = LaneB - LaneWidth * 0.5;                 // 계단 복도의 남쪽 끝
		// 방(계단 복도 남쪽) — 넓으면 동서 둘로 나눈다(칸막이 · 가구가 같은 값을 쓴다)
		const double RoomSouth = -InnerD * 0.5;
		const double RoomNorth = bStairs ? HallSouth - Wall : InnerD * 0.5;
		const double RoomCenterY = (RoomSouth + RoomNorth) * 0.5;
		const bool bRoomSplit = bStairs && InnerW >= 12.0 && RoomNorth - RoomSouth >= 4.0;
		// 첫 층에 계단 한 줄(A줄, X0 ~ X1)이 서나 — 1층짜리 건물도 옥상 계단이면 선다
		const bool bGroundFlight = bStairs && (Floors > 1 || bRoofStairs);

		/**
		 * **비워 둘 칸**(`ELBShapeKind::Clear`, 203) — 문 앞뒤 · 계단 복도. 벽 밑 잡동사니(드럼통)가 계단 위에 서서 못 올라갔고, `LB.Check`가 여기를
		 * 막은 것을 알린다. 아무것도 세우지 않는다.
		 */
		auto EmitClear = [&](FName What, double X, double Y, double SX, double SY, double Z, double SZ)
		{
			FLBShape Zone = Root;
			Zone.Kind = ELBShapeKind::Clear;
			Zone.ActorKind = What;
			Zone.Name.Reset();
			Zone.Props.Reset();
			Zone.Material = NAME_None;
			Zone.Dig = 0.0;
			const FVector World = Rot.RotateVector(FVector(X, Y, 0.0));
			Zone.Center = Root.Center + FVector2D(World.X, World.Y);
			Zone.Size = FVector(SX, SY, SZ);
			Zone.Z = Root.Z + Z;
			Zone.Yaw = Root.Yaw;
			Zone.bHasYaw = true;
			Out.Add(Zone);
		};

		/**
		 * **복도 → 방 문 자리(층마다, 건물 기준 X)**. 1층은 −¼ · +¼. 2층부터는 복도 남쪽 줄(B줄)의 X0 ~ X1이 그 층 계단(홀수 층)이거나 아랫층 계단이
		 * 올라오는 바닥 구멍(짝수 층)이라, 거기 난 문은 열면 계단 옆구리 · 구멍이었다(203 "문을 열면 벽이 있다"). 걸리는 문은 동쪽 층계참 가운데로
		 * 옮기고, 거기 이미 문이 있으면 뺀다 — 서쪽 방은 방 사이 문으로 들어간다.
		 */
		auto HallDoors = [&](int32 Floor)
		{
			TArray<double> Doors;
			/**
			 * **문은 그 층에 올라와 서는 층계참에 낸다.** 홀수 층은 아래층 계단(A줄)이 동쪽으로 올라 동쪽 층계참에 닿고, 짝수 층(2층부터)은 아래층 계단(B줄)이
			 * 서쪽으로 올라 **서쪽** 층계참에 닿는다. 예전에는 늘 동쪽 층계참이라 짝수 층에서는 문까지 갈 길이 없었다 — 서쪽 층계참과 동쪽 사이가 올라온
			 * 구멍(B줄)과 올라가는 계단(A줄)뿐이다. 그 층의 방 전부가 사람도 AI도 못 들어가는 칸이었다(2026-10-11 `CB.Urban map` 시가지: 14m · 21m 층
			 * 0 / 26 · 0 / 12곳, 그 위아래 홀수 층은 전부 닿음)
			 */
			const bool bArriveWest = Floor >= 2 && Floor % 2 == 0;
			const double Landing = bArriveWest ? (-InnerW * 0.5 + X0) * 0.5 : (X1 + InnerW * 0.5) * 0.5;
			for (const double Wanted : { -InnerW * 0.25, InnerW * 0.25 })
			{
				const bool bHitsStairs = Floor > 0 && Wanted + 0.8 > X0 && Wanted - 0.8 < X1;
				const double At = bHitsStairs ? Landing : Wanted;
				if (!Doors.ContainsByPredicate([At](double Kept) { return FMath::Abs(Kept - At) < 1.6; }))
				{
					Doors.Add(At);
				}
			}
			Doors.Sort();
			return Doors;
		};

		/**
		 * **바깥 문 자리**(1층, 남 · 북 · 서 · 동 — 그 벽을 따라 건물 가운데에서 몇 m). 예전엔 늘 벽 가운데라, 넓은 집의 남쪽 문을 열면 방을 나누는
		 * 칸막이가 문 한가운데를 막았고(칸막이가 X = 0), 북쪽 문은 계단 첫 줄로 열렸다. 문 안쪽 1.3m · 바깥 1.3m에 걸리는 것이 없는 가장 가까운 자리로
		 * 옮긴다 — 안은 칸막이 · 계단, 밖은 다른 벽 · 덩어리 · 엄폐 · 건물 · 울타리(`Around` — 걸을 높이를 막는 것만). 어디에도 못 내면 뺀다.
		 */
		struct FExteriorDoor
		{
			bool bOn = false;
			double At = 0.0;
		};
		FExteriorDoor ExteriorDoors[4];
		{
			TArray<FBox2D> Inside;
			if (bGroundFlight)
			{
				// 첫 단(25cm)은 밟고 넘는다
				Inside.Add(FBox2D(FVector2D(X0 + StepRun, LaneA - LaneWidth * 0.5), FVector2D(X1, LaneA + LaneWidth * 0.5)));
			}
			if (bStairs)
			{
				double From = -InnerW * 0.5;
				for (const double At : HallDoors(0))
				{
					Inside.Add(FBox2D(FVector2D(From, HallSouth - Wall), FVector2D(At - 0.6, HallSouth)));
					From = At + 0.6;
				}
				Inside.Add(FBox2D(FVector2D(From, HallSouth - Wall), FVector2D(InnerW * 0.5, HallSouth)));
			}
			if (bRoomSplit)
			{
				Inside.Add(FBox2D(FVector2D(-Wall * 0.5, RoomSouth), FVector2D(Wall * 0.5, RoomCenterY - 0.6)));
				Inside.Add(FBox2D(FVector2D(-Wall * 0.5, RoomCenterY + 0.6), FVector2D(Wall * 0.5, RoomNorth)));
			}
			auto OutsideBlocked = [&](const FVector2D& Local)
			{
				const FVector World = Rot.RotateVector(FVector(Local.X, Local.Y, 0.0));
				const FVector2D Point = Root.Center + FVector2D(World.X, World.Y);
				for (const FLBShape& Other : Around)
				{
					if (Other.Z - Root.Z >= 2.0 || Other.Top() - Root.Z <= 0.45)
					{
						continue;
					}
					const FVector2D L = (Point - Other.Center).GetRotated(-Other.Yaw);
					if (FMath::Abs(L.X) <= Other.Size.X * 0.5 && FMath::Abs(L.Y) <= Other.Size.Y * 0.5)
					{
						return true;
					}
				}
				return false;
			};
			const TCHAR Names[4] = { TEXT('s'), TEXT('n'), TEXT('w'), TEXT('e') };
			const TCHAR* SideWords[4] = { TEXT("남"), TEXT("북"), TEXT("서"), TEXT("동") };
			int32 Dropped = 0;
			int32 Wanted = 0;
			for (int32 SideIndex = 0; SideIndex < 4; ++SideIndex)
			{
				if (!P.Doors.Contains(FString::Chr(Names[SideIndex])))
				{
					continue;
				}
				++Wanted;
				const bool bAlongX = SideIndex < 2;
				const FVector2D Inward = SideIndex == 0 ? FVector2D(0.0, 1.0) : SideIndex == 1 ? FVector2D(0.0, -1.0) : SideIndex == 2 ? FVector2D(1.0, 0.0) : FVector2D(-1.0, 0.0);
				const FVector2D Along = bAlongX ? FVector2D(1.0, 0.0) : FVector2D(0.0, 1.0);
				const double Face = bAlongX ? InnerD * 0.5 : InnerW * 0.5;
				const double Reach = (bAlongX ? InnerW : InnerD) * 0.5 - 0.9;
				for (int32 Try = 0; Try * 0.25 <= Reach + KINDA_SMALL_NUMBER; ++Try)
				{
					bool bFound = false;
					for (const double Sign : { 1.0, -1.0 })
					{
						if (Try == 0 && Sign < 0.0)
						{
							continue;
						}
						const double At = Sign * Try * 0.25;
						const FVector2D InnerFace = Along * At - Inward * Face;
						/**
						 * 안쪽은 **상자째**(문 폭 ±0.9 · 깊이 1.3m) 겹침을 본다 — 예전엔 0.45m 간격의 점 다섯이라 칸막이(벽 두께 0.2m)가 점 사이로 빠져, 문 바로 안에
						 * 칸막이가 선 문이 맵 여덟 곳에 22개였다(`LB.Check all`의 "문 앞 막힘 … 제 건물의 벽", 2026-10-15). 바깥은 점으로(건물 · 울타리는 두껍다)
						 */
						FBox2D InnerZone(ForceInit);
						InnerZone += InnerFace + Along * -0.9 + Inward * 0.05;
						InnerZone += InnerFace + Along * 0.9 + Inward * 1.3;
						bool bBlocked = Inside.ContainsByPredicate([&InnerZone](const FBox2D& Box) { return Box.Intersect(InnerZone); });
						for (const double Depth : { 0.3, 0.8, 1.3 })
						{
							for (const double Lateral : { -0.9, -0.45, 0.0, 0.45, 0.9 })
							{
								const FVector2D OutPoint = InnerFace - Inward * (Wall + Depth) + Along * Lateral * 0.75;
								bBlocked = bBlocked || OutsideBlocked(OutPoint);
							}
						}
						if (!bBlocked)
						{
							ExteriorDoors[SideIndex] = { true, At };
							bFound = true;
							break;
						}
					}
					if (bFound)
					{
						break;
					}
				}
				if (!ExteriorDoors[SideIndex].bOn)
				{
					++Dropped;
					Warnings.Add(FString::Printf(TEXT("%d째 줄: %s쪽 문을 벽 어디에 내도 안이나 밖이 막혀서(칸막이 · 계단 · 바로 앞 벽 · 건물) 뺐다"), Root.Line, SideWords[SideIndex]));
				}
			}
			if (Wanted > 0 && Dropped == Wanted)
			{
				Warnings.Add(FString::Printf(TEXT("%d째 줄: 건물에 들어갈 바깥 문이 하나도 없다 — door=를 다른 쪽으로"), Root.Line));
			}
		}

		/**
		 * **1층 바닥판**(5cm) — 없으면 1층 방바닥이 땅(풀밭 · 흙)이라 집 안이 들판처럼 보였다(2026-09-28 `tour` 방 사진). 5cm라 걸음 · 계단 첫 단을
		 * 막지 않고, 검사는 땅 높이로 본다(낮은 판은 걸어서 넘는다).
		 */
		Emit(ELBShapeKind::Platform, 0.0, 0.0, InnerW, InnerD, 0.0, 0.05, P.FloorMaterial);

		for (int32 Floor = 0; Floor < Floors; ++Floor)
		{
			const double Z0 = Floor * H;

			// ---- 바깥벽 넷(남북은 폭 전체, 동서는 그 사이)
			struct FSide
			{
				TCHAR Name;
				bool bAlongX;
				double Fixed;
				double Length;
			};
			const FSide Sides[4] = {
				{ TEXT('s'), true, -D * 0.5 + Wall * 0.5, W },
				{ TEXT('n'), true, D * 0.5 - Wall * 0.5, W },
				{ TEXT('w'), false, -W * 0.5 + Wall * 0.5, InnerD },
				{ TEXT('e'), false, W * 0.5 - Wall * 0.5, InnerD },
			};
			for (int32 SideIndex = 0; SideIndex < 4; ++SideIndex)
			{
				const FSide& Side = Sides[SideIndex];
				TArray<FOpening> Openings;
				const bool bDoor = Floor == 0 && ExteriorDoors[SideIndex].bOn;
				const double DoorAt = ExteriorDoors[SideIndex].At;
				if (bDoor)
				{
					Openings.Add({ DoorAt, 1.4, 0.0, 2.3 });
					// 바깥을 본다(남 -90 · 북 90 · 서 180 · 동 0).
					const double Face = Side.Name == TEXT('s') ? -90.0 : Side.Name == TEXT('n') ? 90.0 : Side.Name == TEXT('w') ? 180.0 : 0.0;
					EmitDoor(Side.bAlongX ? DoorAt : Side.Fixed, Side.bAlongX ? Side.Fixed : DoorAt, Z0, Face, DoorFor(Side.Name), 1.4);
					// 문 앞뒤 1.2m — 벽 두께를 사이에 두고
					EmitClear(TEXT("Door"), Side.bAlongX ? DoorAt : Side.Fixed, Side.bAlongX ? Side.Fixed : DoorAt,
						Side.bAlongX ? 1.4 : Wall + 2.4, Side.bAlongX ? Wall + 2.4 : 1.4, Z0, 2.3);
				}
				// 북벽 1층 이상은 계단이 붙어 있어 창을 내지 않는다(계단 위에서 밖이 훤히 보이면 계단이 저격 자리가 된다).
				if (P.Exterior.bStorefront && Floor == 0 && Side.Name == TEXT('s'))
				{
					/**
					 * **가게 앞 유리**(대기열 91) — 1층 남쪽은 0.5 ~ 2.9m 큰 구멍(2.4m 폭). 유리판을 장식으로 덮지 않고 진짜 구멍으로 둔다 — 덮으면 밖에서는
					 * 안이 안 보이는데 안에서는 쏠 수 있다(장식은 부딪히지 않아 총알 · 시야가 지난다).
					 */
					const double Top = FMath::Min(2.9, H - 0.55);
					const int32 Count = FMath::Max(0, FMath::FloorToInt((Side.Length - 1.6) / 3.2));
					for (int32 i = 0; i < Count; ++i)
					{
						const double At = -Side.Length * 0.5 + (i + 1) * Side.Length / (Count + 1);
						if (!bDoor || FMath::Abs(At - DoorAt) > 2.0)
						{
							Openings.Add({ At, 2.4, 0.5, Top });
						}
					}
				}
				else if (P.bWindows && !(Side.Name == TEXT('n') && bStairs))
				{
					const int32 Count = FMath::Max(0, FMath::FloorToInt((Side.Length - 2.0) / 3.5));
					for (int32 i = 0; i < Count; ++i)
					{
						const double At = -Side.Length * 0.5 + (i + 1) * Side.Length / (Count + 1);
						if (!bDoor || FMath::Abs(At - DoorAt) > 1.6)
						{
							Openings.Add({ At, 1.2, 1.0, 2.1 });
						}
					}
				}
				Openings.Sort([](const FOpening& A, const FOpening& B) { return A.At < B.At; });
				/**
				 * **장식** — 창마다 틀(양옆 · 위), 바깥으로 튀어나온 창턱, 윗층 창 셋 중 하나 아래 실외기. 문은 틀만. 전부 `Trim`(부딪히지 않음).
				 * 바깥 방향: 남 −Y · 북 +Y · 서 −X · 동 +X(건물 기준).
				 */
				if (P.bTrim)
				{
					const double OutSign = (Side.Name == TEXT('s') || Side.Name == TEXT('w')) ? -1.0 : 1.0;
					auto TrimAt = [&](double Along, double Outward, double SAlong, double SOut, double Z, double SZ, FName Material)
					{
						if (Side.bAlongX)
						{
							Emit(ELBShapeKind::Trim, Along, Side.Fixed + OutSign * Outward, SAlong, SOut, Z, SZ, Material);
						}
						else
						{
							Emit(ELBShapeKind::Trim, Side.Fixed + OutSign * Outward, Along, SOut, SAlong, Z, SZ, Material);
						}
					};
					int32 WindowIndex = 0;
					for (const FOpening& O : Openings)
					{
						const bool bIsDoor = O.Bottom <= 0.01;
						const double Depth = Wall + 0.06;
						const double Half = O.Width * 0.5;
						TrimAt(O.At - Half - 0.04, 0.0, 0.08, Depth, Z0 + O.Bottom, O.Top - O.Bottom + 0.08, P.TrimMaterial);
						TrimAt(O.At + Half + 0.04, 0.0, 0.08, Depth, Z0 + O.Bottom, O.Top - O.Bottom + 0.08, P.TrimMaterial);
						TrimAt(O.At, 0.0, O.Width + 0.16, Depth, Z0 + O.Top, 0.1, P.TrimMaterial);
						if (!bIsDoor)
						{
							TrimAt(O.At, Wall * 0.5 + 0.06, O.Width + 0.3, 0.14, Z0 + O.Bottom - 0.07, 0.07, P.LedgeMaterial);
							if (Floor > 0 && (WindowIndex + Floor + FMath::Abs(static_cast<int32>(Root.Line))) % 3 == 0)
							{
								TrimAt(O.At, Wall * 0.5 + 0.24, 0.8, 0.45, Z0 + O.Bottom - 0.75, 0.55, TEXT("Metal"));
							}
							++WindowIndex;
						}
					}
				}
				double Cursor = -Side.Length * 0.5;
				auto Piece = [&](double From, double To, double Bottom, double Top)
				{
					const double Mid = (From + To) * 0.5;
					const double Len = To - From;
					if (Side.bAlongX)
					{
						Emit(ELBShapeKind::Wall, Mid, Side.Fixed, Len, Wall, Z0 + Bottom, Top - Bottom, P.WallMaterial);
					}
					else
					{
						Emit(ELBShapeKind::Wall, Side.Fixed, Mid, Wall, Len, Z0 + Bottom, Top - Bottom, P.WallMaterial);
					}
				};
				for (const FOpening& O : Openings)
				{
					Piece(Cursor, O.At - O.Width * 0.5, 0.0, H);
					Piece(O.At - O.Width * 0.5, O.At + O.Width * 0.5, 0.0, O.Bottom);
					Piece(O.At - O.Width * 0.5, O.At + O.Width * 0.5, O.Top, H);
					Cursor = O.At + O.Width * 0.5;
				}
				Piece(Cursor, Side.Length * 0.5, 0.0, H);
			}

			// ---- 칸막이: 계단 복도와 방 사이(문 둘), 넓으면 방을 동서로 한 번 더(문 하나)
			if (bStairs)
			{
				const double Y = HallSouth - Wall * 0.5;
				auto Partition = [&](double From, double To) { Emit(ELBShapeKind::Wall, (From + To) * 0.5, Y, To - From, Wall, Z0, H, P.WallMaterial); };
				auto Lintel = [&](double At) { Emit(ELBShapeKind::Wall, At, Y, 1.2, Wall, Z0 + 2.3, H - 2.3, P.WallMaterial); };
				const TArray<double> Doors = HallDoors(Floor);
				double From = -InnerW * 0.5;
				for (const double At : Doors)
				{
					Partition(From, At - 0.6);
					Lintel(At);
					From = At + 0.6;
					EmitClear(TEXT("Door"), At, Y, 1.2, Wall + 2.4, Z0, 2.3);
				}
				Partition(From, InnerW * 0.5);
				// 방 문(여닫이, 방 쪽을 본다) — 계단 복도에서 들어가며 연다.
				if (P.bInteriorDoors)
				{
					for (const double At : Doors)
					{
						EmitDoor(At, Y, Z0, -90.0, TEXT("Hinged"), 1.2);
					}
				}
				if (bRoomSplit)
				{
					const double RoomMid = (-InnerD * 0.5 + HallSouth - Wall) * 0.5;
					const double Top = HallSouth - Wall;
					const double Bottom = -InnerD * 0.5;
					Emit(ELBShapeKind::Wall, 0.0, (Bottom + RoomMid - 0.6) * 0.5, Wall, RoomMid - 0.6 - Bottom, Z0, H, P.WallMaterial);
					Emit(ELBShapeKind::Wall, 0.0, (RoomMid + 0.6 + Top) * 0.5, Wall, Top - RoomMid - 0.6, Z0, H, P.WallMaterial);
					Emit(ELBShapeKind::Wall, 0.0, RoomMid, Wall, 1.2, Z0 + 2.3, H - 2.3, P.WallMaterial);
					if (P.bInteriorDoors)
					{
						EmitDoor(0.0, RoomMid, Z0, 0.0, TEXT("Hinged"), 1.2);
					}
					EmitClear(TEXT("Door"), 0.0, RoomMid, Wall + 2.4, 1.2, Z0, 2.3);
				}
			}

			// ---- 계단: 짝수 층은 A줄 동쪽으로, 홀수 층은 B줄 서쪽으로
			if (bStairs && (Floor < Floors - 1 || bRoofStairs))
			{
				const bool bEast = Floor % 2 == 0;
				const double Lane = bEast ? LaneA : LaneB;
				for (int32 Step = 0; Step < Steps; ++Step)
				{
					const double X = bEast ? X0 + (Step + 0.5) * StepRun : X1 - (Step + 0.5) * StepRun;
					Emit(ELBShapeKind::Block, X, Lane, StepRun, LaneWidth, Z0, (Step + 1) * Rise, P.StairMaterial);
				}
			}

			// ---- 윗층 바닥(이번 층 계단이 도착하는 줄은 구멍)
			if (Floor < Floors - 1)
			{
				const double Top = Z0 + H - Slab;
				const double HoleLane = Floor % 2 == 0 ? LaneA : LaneB;
				const double HoleS = HoleLane - LaneWidth * 0.5;
				const double HoleN = HoleLane + LaneWidth * 0.5;
				const double Left = -InnerW * 0.5, Right = InnerW * 0.5, South = -InnerD * 0.5, North = InnerD * 0.5;
				// 바닥판과 그 밑 천장(같은 조각 — 계단 구멍은 천장에도 뚫린다). 천장 두께 2cm — `Emit`이 2cm 밑은 버린다(1cm로 했다가 하나도 안 섰다)
				auto SlabAt = [&](double X, double Y, double SX, double SY)
				{
					Emit(ELBShapeKind::Platform, X, Y, SX, SY, Top, Slab, P.FloorMaterial);
					if (!P.CeilingMaterial.IsNone())
					{
						Emit(ELBShapeKind::Trim, X, Y, SX, SY, Top - 0.025, 0.02, P.CeilingMaterial);
					}
				};
				if (bStairs)
				{
					SlabAt(0.0, (South + HoleS) * 0.5, InnerW, HoleS - South);
					SlabAt(0.0, (HoleN + North) * 0.5, InnerW, North - HoleN);
					SlabAt((Left + X0) * 0.5, HoleLane, X0 - Left, LaneWidth);
					SlabAt((X1 + Right) * 0.5, HoleLane, Right - X1, LaneWidth);
				}
				else
				{
					SlabAt(0.0, 0.0, InnerW, InnerD);
				}
			}
		}
		// 계단 복도 전부(두 줄 · 양 끝 층계참) — 맨 아래부터 마지막 계단이 닿는 층 위 2m까지. 층계참 · 계단 구멍 둘레에 잡동사니가 서면 못 오른다
		if (bGroundFlight)
		{
			const int32 Flights = Floors - 1 + (bRoofStairs ? 1 : 0);
			EmitClear(TEXT("Stair"), 0.0, (HallSouth + InnerD * 0.5) * 0.5, InnerW, InnerD * 0.5 - HallSouth, 0.0, Flights * H + 2.0);
		}
		/**
		 * **건물 발자국 — 기초 자리**(대기열 86). 스펙은 땅을 모른다 — 판에서 레벨 빌더가 이 칸 밑 땅을 재어, 비탈이면 가장 낮은 땅까지 기초 상자를
		 * 내린다(`BuildFoundations`). 칸은 땅 밑(−0.3 ~ −0.05m)에 둔다 — 땅 위 높이면 벽 밑 잡동사니가 발자국 칸에 걸려 바깥벽에 붙어 서지 못했다.
		 */
		EmitClear(TEXT("Footprint"), 0.0, 0.0, W, D, -0.3, 0.25);

		/**
		 * **실내 가구**(`furnish=` — 종류 열둘, `LevelBuilderFurnish.cpp`). 방(계단 복도 남쪽 — 넓으면 동서 둘)마다 쓰임(거실 · 부엌 · 침실 · 교실 …)을
		 * 골라 벽을 따라 세우고 가운데를 채운다. 빈 상자 방은 방 싸움이 "모퉁이 둘"뿐이었다.
		 */
		if (!P.Furnish.IsEmpty() && P.Furnish != TEXT("none"))
		{
			if (!LBFurnish::IsKnownStyle(P.Furnish))
			{
				Warnings.Add(FString::Printf(TEXT("%d째 줄: 모르는 furnish=%s (%s)"), Root.Line, *P.Furnish, *LBFurnish::KnownStyles()));
			}
			LBFurnish::FContext Context;
			Context.Root = &Root;
			Context.Style = P.Furnish;
			Context.Floors = Floors;
			Context.FloorHeight = H;
			Context.bStairs = bStairs;
			Context.bWindows = P.bWindows;
			Context.bNorthInterior = bStairs;
			Context.Slab = Slab;
			Context.bRoof = P.bRoof;
			Context.bLights = P.bLights;
			Context.RoomsOn = [&](int32) -> TArray<LBFurnish::FRoom>
			{
				TArray<LBFurnish::FRoom> Rooms;
				if (bRoomSplit)
				{
					Rooms.Add({ -InnerW * 0.5, -Wall * 0.5, RoomSouth, RoomNorth, false, true });
					Rooms.Add({ Wall * 0.5, InnerW * 0.5, RoomSouth, RoomNorth, true, false });
				}
				else
				{
					Rooms.Add({ -InnerW * 0.5, InnerW * 0.5, RoomSouth, RoomNorth, false, false });
				}
				return Rooms;
			};
			Context.DoorsOn = [&](int32 Floor) -> TArray<FVector2D>
			{
				// 문 앞 — 이 층의 문 자리(바깥문은 1층만).
				TArray<FVector2D> Doors;
				if (Floor == 0)
				{
					if (ExteriorDoors[0].bOn) { Doors.Add(FVector2D(ExteriorDoors[0].At, -InnerD * 0.5)); }
					if (ExteriorDoors[1].bOn) { Doors.Add(FVector2D(ExteriorDoors[1].At, InnerD * 0.5)); }
					if (ExteriorDoors[2].bOn) { Doors.Add(FVector2D(-InnerW * 0.5, ExteriorDoors[2].At)); }
					if (ExteriorDoors[3].bOn) { Doors.Add(FVector2D(InnerW * 0.5, ExteriorDoors[3].At)); }
				}
				if (bStairs)
				{
					for (const double At : HallDoors(Floor))
					{
						Doors.Add(FVector2D(At, RoomNorth));
					}
				}
				if (bRoomSplit)
				{
					Doors.Add(FVector2D(0.0, RoomCenterY));
				}
				return Doors;
			};
			LBFurnish::Furnish(Context, Out);
			/**
			 * **가구 방은 통째로 비워 둔다**(`Clear` 종류 `Room`) — 판의 벽 밑 잡동사니(드럼통 · 타이어 · 잔해 · 쓰레기)가 칸막이 · 바깥벽 안쪽을 따라 방 안에
			 * 섰다(침대 옆 타이어, 책상 앞 잔해 — 2026-12-04 `roomtour` 한 맵에 31개, "건물 내부가 이상하다"). 바깥벽 바깥쪽은 이 칸 밖이라 그대로 선다.
			 */
			for (int32 Floor = 0; Floor < Floors; ++Floor)
			{
				for (const LBFurnish::FRoom& Room : Context.RoomsOn(Floor))
				{
					EmitClear(TEXT("Room"), (Room.X0 + Room.X1) * 0.5, (Room.Y0 + Room.Y1) * 0.5, Room.X1 - Room.X0, Room.Y1 - Room.Y0, Floor * H, H - Slab);
				}
			}
		}

		/**
		 * **층 띠 · 처마** — 층이 바뀌는 선마다 바깥에 얇은 띠, 지붕 가장자리에 처마 한 줄. 네모 상자가 층을 가진 건물로 읽힌다.
		 */
		if (P.bTrim)
		{
			auto Ring = [&](double Z, double Height, double Outward)
			{
				Emit(ELBShapeKind::Trim, 0.0, -D * 0.5 - Outward * 0.5 + 0.02, W + Outward * 2.0, Outward + 0.04, Z, Height, P.LedgeMaterial);
				Emit(ELBShapeKind::Trim, 0.0, D * 0.5 + Outward * 0.5 - 0.02, W + Outward * 2.0, Outward + 0.04, Z, Height, P.LedgeMaterial);
				Emit(ELBShapeKind::Trim, -W * 0.5 - Outward * 0.5 + 0.02, 0.0, Outward + 0.04, D, Z, Height, P.LedgeMaterial);
				Emit(ELBShapeKind::Trim, W * 0.5 + Outward * 0.5 - 0.02, 0.0, Outward + 0.04, D, Z, Height, P.LedgeMaterial);
			};
			for (int32 Floor = 1; Floor < Floors; ++Floor)
			{
				Ring(Floor * H - 0.12, 0.18, 0.06);
			}
			if (P.bRoof)
			{
				Ring(Floors * H - 0.1, 0.35, 0.14);
			}
		}
		if (P.bRoof && bRoofStairs)
		{
			// 계단이 도착하는 줄만 비운 지붕(층 바닥과 같은 네 조각 — 벽 두께까지 덮는다).
			const double Z = Floors * H;
			const double HoleLane = (Floors - 1) % 2 == 0 ? LaneA : LaneB;
			const double HoleS = HoleLane - LaneWidth * 0.5;
			const double HoleN = HoleLane + LaneWidth * 0.5;
			Emit(ELBShapeKind::Platform, 0.0, (-D * 0.5 + HoleS) * 0.5, W, HoleS + D * 0.5, Z, 0.3, P.RoofMaterial);
			Emit(ELBShapeKind::Platform, 0.0, (HoleN + D * 0.5) * 0.5, W, D * 0.5 - HoleN, Z, 0.3, P.RoofMaterial);
			Emit(ELBShapeKind::Platform, (-W * 0.5 + X0) * 0.5, HoleLane, X0 + W * 0.5, LaneWidth, Z, 0.3, P.RoofMaterial);
			Emit(ELBShapeKind::Platform, (X1 + W * 0.5) * 0.5, HoleLane, W * 0.5 - X1, LaneWidth, Z, 0.3, P.RoofMaterial);
			if (!P.CeilingMaterial.IsNone())
			{
				// 맨 위층 천장(벽 안쪽만 — 계단 구멍은 비운다)
				const double South = -InnerD * 0.5, North = InnerD * 0.5;
				Emit(ELBShapeKind::Trim, 0.0, (South + HoleS) * 0.5, InnerW, HoleS - South, Z - 0.025, 0.02, P.CeilingMaterial);
				Emit(ELBShapeKind::Trim, 0.0, (HoleN + North) * 0.5, InnerW, North - HoleN, Z - 0.025, 0.02, P.CeilingMaterial);
				Emit(ELBShapeKind::Trim, (-InnerW * 0.5 + X0) * 0.5, HoleLane, X0 + InnerW * 0.5, LaneWidth, Z - 0.025, 0.02, P.CeilingMaterial);
				Emit(ELBShapeKind::Trim, (X1 + InnerW * 0.5) * 0.5, HoleLane, InnerW * 0.5 - X1, LaneWidth, Z - 0.025, 0.02, P.CeilingMaterial);
			}
			// 옥상 가장자리 낮은 난간(0.5m) — 엎드리면 가려지고, 서서 쏘는 거치 무기는 넘겨 쏜다.
			Emit(ELBShapeKind::Wall, 0.0, -D * 0.5 + Wall * 0.5, W, Wall, Z + 0.3, 0.5, P.WallMaterial);
			Emit(ELBShapeKind::Wall, 0.0, D * 0.5 - Wall * 0.5, W, Wall, Z + 0.3, 0.5, P.WallMaterial);
			Emit(ELBShapeKind::Wall, -W * 0.5 + Wall * 0.5, 0.0, Wall, D - 2.0 * Wall, Z + 0.3, 0.5, P.WallMaterial);
			Emit(ELBShapeKind::Wall, W * 0.5 - Wall * 0.5, 0.0, Wall, D - 2.0 * Wall, Z + 0.3, 0.5, P.WallMaterial);
		}
		else if (P.bRoof)
		{
			Emit(ELBShapeKind::Platform, 0.0, 0.0, W, D, Floors * H, 0.3, P.RoofMaterial);
			if (!P.CeilingMaterial.IsNone())
			{
				Emit(ELBShapeKind::Trim, 0.0, 0.0, InnerW, InnerD, Floors * H - 0.025, 0.02, P.CeilingMaterial);
			}
		}

		// ---- 겉모습(대기열 91) — 경사 지붕 · 담 · 발코니 · 가게 앞 · 껍데기 층 · 필로티. 계단 · 문 자리를 그대로 넘긴다
		if (!P.Exterior.IsEmpty())
		{
			LBExterior::FFrame Frame;
			Frame.Root = &Root;
			Frame.W = W;
			Frame.D = D;
			Frame.H = H;
			Frame.Floors = Floors;
			Frame.Wall = Wall;
			Frame.Slab = Slab;
			Frame.InnerW = InnerW;
			Frame.InnerD = InnerD;
			Frame.bStairs = bStairs;
			Frame.X0 = X0;
			Frame.X1 = X1;
			Frame.LaneA = LaneA;
			Frame.LaneB = LaneB;
			Frame.LaneWidth = LaneWidth;
			Frame.HallSouth = HallSouth;
			Frame.StepRun = StepRun;
			Frame.bRoof = P.bRoof;
			Frame.bRoofAccess = bRoofStairs;
			Frame.WallMaterial = P.WallMaterial.IsNone() ? FName(TEXT("Plaster")) : P.WallMaterial;
			Frame.RoofMaterial = P.RoofMaterial;
			Frame.LedgeMaterial = P.LedgeMaterial;
			Frame.StairMaterial = P.StairMaterial;
			Frame.bSouthDoor = ExteriorDoors[0].bOn;
			Frame.SouthDoorAt = ExteriorDoors[0].At;
			Frame.FirstPiece = FirstPiece;
			LBExterior::Decorate(Frame, P.Exterior, Out, Warnings);
		}
	}
}

int32 FLBLevelSpec::CountActors(FName Kind) const
{
	int32 Count = 0;
	for (const FLBShape& Shape : Shapes)
	{
		Count += Shape.Kind == ELBShapeKind::Actor && Shape.ActorKind == Kind ? 1 : 0;
	}
	return Count;
}

namespace LBWallTrim
{
	/**
	 * **홀로 선 벽에 갓돌 · 밑단 · 기둥을 두른다**(전부 `Trim` — 부딪히지 않고 검사 · 내비가 안 본다).
	 *
	 * 울타리와 스펙의 `Wall`은 늘린 상자 하나라, 재질을 입혀도 **판자 한 장**으로 읽혔다(레벨빌더.md "아직 없는 것 — 예쁜 조각").
	 * 벽 윗면을 덮는 갓돌(조금 넓고 얇은 판), 땅에 닿는 밑단, 몇 m마다 조금 튀어나온 기둥이 있으면 같은 상자가 **쌓아 올린 담**이 된다.
	 * 싸움의 모양은 벽 상자가 정하고 이것은 보이기만 한다 — 기둥 16cm가 엄폐나 걸음을 바꾸면 안 된다.
	 * 건물 벽은 건물이 따로 두른다(층 띠 · 처마). 낮은 벽(1.2m 밑)은 엄폐라 두르지 않는다.
	 */
	void Emit(const FLBShape& Wall, double PilasterEvery, TArray<FLBShape>& Out)
	{
		if (Wall.Kind != ELBShapeKind::Wall || Wall.Size.Z < 1.2)
		{
			return;
		}
		const bool bAlongX = Wall.Size.X >= Wall.Size.Y;
		const double Length = bAlongX ? Wall.Size.X : Wall.Size.Y;
		const double Thick = bAlongX ? Wall.Size.Y : Wall.Size.X;
		if (Length < 2.0)
		{
			return;
		}
		const double Rad = FMath::DegreesToRadians(Wall.Yaw);
		const FVector2D AxisX(FMath::Cos(Rad), FMath::Sin(Rad));
		const FVector2D AxisY(-AxisX.Y, AxisX.X);
		const FVector2D Dir = bAlongX ? AxisX : AxisY;
		auto Piece = [&](double Along, double SAlong, double SThick, double Z, double SZ)
		{
			FLBShape T = Wall;
			T.Kind = ELBShapeKind::Trim;
			T.Center = Wall.Center + Dir * Along;
			T.Size = bAlongX ? FVector(SAlong, SThick, SZ) : FVector(SThick, SAlong, SZ);
			T.Z = Z;
			// 콘크리트 — 회벽 · 흙벽돌 어느 벽에도 갓돌 · 기둥은 굳은 돌이 어울린다.
			T.Material = TEXT("Rock");
			T.Props.Reset();
			T.Name.Reset();
			Out.Add(T);
		};
		Piece(0.0, Length + 0.1, Thick + 0.12, Wall.Top(), 0.1);
		Piece(0.0, Length + 0.02, Thick + 0.08, Wall.Z, 0.28);
		const int32 Spans = FMath::Max(1, FMath::RoundToInt(Length / FMath::Max(1.0, PilasterEvery)));
		for (int32 I = 0; I <= Spans; ++I)
		{
			const double At = FMath::Clamp(-Length * 0.5 + Length * I / Spans, -Length * 0.5 + 0.18, Length * 0.5 - 0.18);
			Piece(At, 0.36, Thick + 0.16, Wall.Z, Wall.Size.Z);
		}
	}
}

bool FLevelBuilderParser::Parse(const FString& Text, FLBLevelSpec& Out, TArray<FString>& OutErrors)
{
	Out = FLBLevelSpec();
	TArray<FString> Lines;
	Text.ParseIntoArray(Lines, TEXT("\n"), false);
	bool bHeader = false;
	TArray<FLBShape> Authored;
	// 건물은 다 읽은 뒤에 펼친다(문 바깥을 보려고 — 아래 "건물 펼치기")
	TArray<TPair<FLBShape, LBBuilding::FParams>> PendingBuildings;

	for (int32 Index = 0; Index < Lines.Num(); ++Index)
	{
		const int32 LineNo = Index + 1;
		FString Line = Lines[Index];
		int32 Hash = INDEX_NONE;
		if (Line.FindChar(TEXT('#'), Hash))
		{
			Line.LeftInline(Hash);
		}
		Line.TrimStartAndEndInline();
		if (Line.IsEmpty())
		{
			continue;
		}
		TArray<FString> Tokens = LBParse::Tokenize(Line);
		const FString Kind = Tokens[0].ToLower();
		auto Error = [&OutErrors, LineNo](const FString& Message)
		{
			OutErrors.Add(FString::Printf(TEXT("%d째 줄: %s"), LineNo, *Message));
		};

		if (Kind == TEXT("level"))
		{
			bHeader = true;
			for (int32 T = 1; T < Tokens.Num(); ++T)
			{
				FString Key, Args;
				TArray<double> Nums;
				if (LBParse::SplitCall(Tokens[T], Key, Args))
				{
					if (!LBParse::Numbers(Args, Nums))
					{
						Error(FString::Printf(TEXT("`%s`의 숫자를 못 읽었다"), *Tokens[T]));
						continue;
					}
					if (Key == TEXT("size") && Nums.Num() >= 2)
					{
						Out.Size = FVector2D(FMath::Max(1.0, Nums[0]), FMath::Max(1.0, Nums[1]));
					}
					else if (Key == TEXT("walls"))
					{
						Out.WallHeight = FMath::Max(0.0, Nums[0]);
						Out.WallThickness = Nums.Num() >= 2 ? FMath::Max(0.05, Nums[1]) : Out.WallThickness;
					}
					else if (Key == TEXT("outskirts"))
					{
						Out.OutskirtWidth = FMath::Max(0.0, Nums[0]);
						Out.OutskirtHeight = Nums.Num() >= 2 ? FMath::Max(0.0, Nums[1]) : 0.0;
					}
					else
					{
						Error(FString::Printf(TEXT("`Level`이 모르는 `%s`"), *Key));
					}
				}
				else if (Tokens[T].StartsWith(TEXT("mirror=")))
				{
					Out.Mirror = Tokens[T].RightChop(7).ToLower();
					if (Out.Mirror == TEXT("none"))
					{
						Out.Mirror.Reset();
					}
					else if (Out.Mirror != TEXT("x") && Out.Mirror != TEXT("y") && Out.Mirror != TEXT("point"))
					{
						Error(FString::Printf(TEXT("mirror는 x · y · point · none 중 하나다(`%s`)"), *Out.Mirror));
						Out.Mirror.Reset();
					}
				}
				else if (Tokens[T].StartsWith(TEXT("floor="), ESearchCase::IgnoreCase))
				{
					Out.FloorMaterial = FName(*Tokens[T].RightChop(6));
				}
				else if (Tokens[T].StartsWith(TEXT("bounds="), ESearchCase::IgnoreCase))
				{
					const FString Value = Tokens[T].RightChop(7);
					Out.bOpenBounds = Value.Equals(TEXT("open"), ESearchCase::IgnoreCase);
					if (!Out.bOpenBounds && !Value.Equals(TEXT("wall"), ESearchCase::IgnoreCase))
					{
						Error(FString::Printf(TEXT("bounds는 open · wall 중 하나다(`%s`)"), *Value));
					}
				}
				else if (Tokens[T].StartsWith(TEXT("outskirtmat="), ESearchCase::IgnoreCase))
				{
					Out.OutskirtMaterial = FName(*Tokens[T].RightChop(12));
				}
				else if (Tokens[T].ToLower() == TEXT("nofloor"))
				{
					Out.bFloor = false;
				}
				else if (Tokens[T].StartsWith(TEXT("dress="), ESearchCase::IgnoreCase))
				{
					const FString Value = Tokens[T].RightChop(6);
					Out.bDress = !(Value.Equals(TEXT("off"), ESearchCase::IgnoreCase) || Value.Equals(TEXT("false"), ESearchCase::IgnoreCase) || Value == TEXT("0"));
				}
				else if (Tokens[T].StartsWith(TEXT("scatter="), ESearchCase::IgnoreCase))
				{
					Out.ScatterScale = FMath::Clamp(FCString::Atod(*Tokens[T].RightChop(8)), 0.0, 4.0);
				}
				else if (Tokens[T].StartsWith(TEXT("navroads="), ESearchCase::IgnoreCase))
				{
					const FString Value = Tokens[T].RightChop(9);
					Out.bNavRoads = Value.Equals(TEXT("on"), ESearchCase::IgnoreCase) || Value.Equals(TEXT("true"), ESearchCase::IgnoreCase) || Value == TEXT("1");
				}
				else if (Tokens[T].StartsWith(TEXT("streets="), ESearchCase::IgnoreCase))
				{
					const FString Value = Tokens[T].RightChop(8);
					Out.bStreets = Value.Equals(TEXT("on"), ESearchCase::IgnoreCase) || Value.Equals(TEXT("true"), ESearchCase::IgnoreCase) || Value == TEXT("1");
				}
				else if (Out.Name.IsEmpty())
				{
					Out.Name = Tokens[T];
				}
			}
			continue;
		}

		if (Kind == TEXT("terrain"))
		{
			Out.bTerrain = true;
			for (int32 T = 1; T < Tokens.Num(); ++T)
			{
				FString Key, Args;
				TArray<double> Nums;
				if (LBParse::SplitCall(Tokens[T], Key, Args) && LBParse::Numbers(Args, Nums) && Nums.Num() > 0)
				{
					if (Key == TEXT("height")) { Out.TerrainHeight = FMath::Clamp(Nums[0], 0.0, 200.0); }
					else if (Key == TEXT("scale")) { Out.TerrainScale = FMath::Max(10.0, Nums[0]); }
					else if (Key == TEXT("seed")) { Out.TerrainSeed = FMath::RoundToInt(Nums[0]); }
					else if (Key == TEXT("cell")) { Out.TerrainCell = FMath::Clamp(Nums[0], 1.0, 50.0); }
					else if (Key == TEXT("clear")) { Out.TerrainClear = FMath::Max(0.0, Nums[0]); }
					else if (Key == TEXT("edge")) { Out.TerrainEdge = FMath::Max(0.0, Nums[0]); }
					else if (Key == TEXT("ridgescale")) { Out.TerrainRidgeScale = FMath::Max(100.0, Nums[0]); }
					else if (Key == TEXT("ridgeclear")) { Out.TerrainRidgeClear = FMath::Max(0.0, Nums[0]); }
					else { Error(FString::Printf(TEXT("`Terrain`이 모르는 `%s`"), *Key)); }
				}
				else if (Tokens[T].StartsWith(TEXT("mat="), ESearchCase::IgnoreCase))
				{
					Out.TerrainMaterial = FName(*Tokens[T].RightChop(4));
				}
				else if (Tokens[T].StartsWith(TEXT("overlay="), ESearchCase::IgnoreCase))
				{
					Out.TerrainOverlayFile = Tokens[T].RightChop(8);
				}
				else if (Tokens[T].StartsWith(TEXT("paintmats="), ESearchCase::IgnoreCase))
				{
					TArray<FString> Names;
					Tokens[T].RightChop(10).ParseIntoArray(Names, TEXT(","));
					Out.TerrainOverlayMaterials.Reset();
					for (const FString& Name : Names)
					{
						Out.TerrainOverlayMaterials.Add(FName(*Name));
					}
				}
				else
				{
					Error(FString::Printf(TEXT("`Terrain`의 `%s`를 못 읽었다"), *Tokens[T]));
				}
			}
			continue;
		}

		FLBShape Shape;
		Shape.Line = LineNo;
		bool bHasSize = false;
		bool bBuilding = false;
		// 부서진 벽 — 구멍(벽 가운데에서 따라 u m · 폭 · 밑 높이 · 높이) · 무너진 윗선(남는 높이의 아래 끝 0 ~ 1).
		TArray<FVector4> WallHoles;
		double WallBroken = 0.0;
		LBBuilding::FParams Building;
		if (Kind == TEXT("wall"))
		{
			Shape.Kind = ELBShapeKind::Wall;
			Shape.Size = FVector(10.0, 0.4, 3.0);
		}
		else if (Kind == TEXT("block"))
		{
			Shape.Kind = ELBShapeKind::Block;
			Shape.Size = FVector(2.0, 2.0, 2.0);
		}
		else if (Kind == TEXT("cover"))
		{
			Shape.Kind = ELBShapeKind::CoverLow;
			Shape.Size = FVector(1.0, 1.0, 1.1);
		}
		else if (Kind == TEXT("platform"))
		{
			Shape.Kind = ELBShapeKind::Platform;
			Shape.Size = FVector(4.0, 4.0, 0.3);
		}
		else if (Kind == TEXT("building") || Kind == TEXT("tower"))
		{
			// 펼치기 전의 뿌리 — 크기 · 자리 · 회전만 쓴다. 아래의 `bBuilding`이 펼친다.
			Shape.Kind = ELBShapeKind::Block;
			Shape.Size = FVector(10.0, 8.0, 3.5);
			bBuilding = true;
			Building.Floors = Kind == TEXT("tower") ? 8 : 2;
			Building.bRoofAccess = Kind == TEXT("tower");
			/**
			 * **건물 종류**(`type=shop`) — 실내 + 겉모습 기본값. 줄의 다른 낱말보다 **먼저** 넣는다 — 그래야 같은 줄에 적은 `floors(3)` · `mat=`가 이긴다
			 * (낱말 차례대로 읽으면 `mat=Brick type=shop`에서 종류가 벽돌을 덮었다).
			 */
			for (int32 T = 1; T < Tokens.Num(); ++T)
			{
				if (!Tokens[T].StartsWith(TEXT("type="), ESearchCase::IgnoreCase))
				{
					continue;
				}
				LBFurnish::FTypeDefaults Type;
				if (LBFurnish::TypeDefaults(Tokens[T].RightChop(5).ToLower(), Type))
				{
					Building.Floors = Type.Floors;
					Building.FloorHeight = Type.FloorHeight;
					Building.WallMaterial = Type.WallMaterial;
					Shape.Material = Type.WallMaterial;
					Building.FloorMaterial = Type.FloorMaterial;
					Building.RoofMaterial = Type.RoofMaterial;
					Building.DoorType = Type.DoorType;
					Building.DoorMaterial = Type.DoorMaterial;
					Building.bWindows = Type.Windows != 0;
					Building.Furnish = Type.Furnish;
					if (!Type.CeilingMaterial.IsNone())
					{
						Building.CeilingMaterial = Type.CeilingMaterial;
					}
				}
				// 겉모습(대기열 91 — 새 종류만, 옛 열둘은 빈 약속이라 예전 그대로)
				if (LBExterior::StyleForType(Tokens[T].RightChop(5).ToLower(), Building.Exterior) && Building.Exterior.bRoofAccess)
				{
					Building.bRoof = true;
					Building.bRoofAccess = true;
				}
			}
		}
		else if (Kind == TEXT("navzone"))
		{
			Shape.Kind = ELBShapeKind::NavZone;
			Shape.Size = FVector(200.0, 200.0, 0.0);
		}
		else if (Kind == TEXT("clear"))
		{
			/**
			 * **비워 둘 곳을 손으로**(`Clear at() size(가로,세로)`) — 건물이 저절로 내는 것(문 앞 · 계단)과 같은 칸이라 빈 땅 나무 · 덤불 · 벽 밑 잡동사니가 피한다.
			 * 활주로 · 헬기장 · 주행로처럼 바닥은 그대로인데 아무것도 서면 안 되는 곳(개발 맵 활주로에 나무가 서서 전투기가 못 떴다 — 2026-10-06).
			 */
			Shape.Kind = ELBShapeKind::Clear;
			Shape.Size = FVector(20.0, 20.0, 30.0);
		}
		else if (Kind == TEXT("mountains"))
		{
			// 산맥 구역 — 크기 칸 셋째가 봉우리 높이(m).
			Shape.Kind = ELBShapeKind::Mountains;
			Shape.Size = FVector(2000.0, 2000.0, 300.0);
		}
		else if (Kind == TEXT("island"))
		{
			// 섬 — 크기 칸 셋째(또는 `h()`)가 물 위로 솟은 높이(m). 3m면 파도 · 상륙정 높이보다 높고 기슭이 완만하다.
			Shape.Kind = ELBShapeKind::Island;
			Shape.Size = FVector(150.0, 100.0, 3.0);
		}
		else if (Kind == TEXT("forest"))
		{
			// 숲 구역 — 크기 칸이 네모(가로 · 세로), 밀도 · 빈터 · 소품은 `이름=값`(`Shape.Props`)으로 받는다.
			Shape.Kind = ELBShapeKind::Forest;
			Shape.Size = FVector(40.0, 40.0, 0.0);
		}
		else if (Kind == TEXT("patch"))
		{
			// 땅 재질 패치 — 판에서는 아무것도 안 한다(랜드스케이프 굽기가 칠한다). 읽기만 해서 오류 줄이 안 나게.
			Shape.Kind = ELBShapeKind::Patch;
			Shape.Size = FVector(20.0, 20.0, 0.0);
		}
		else if (Kind == TEXT("prop"))
		{
			// 소품 — 첫 낱말이 설정 `Props`의 이름, 크기 칸은 배율(1 = 모델 그대로).
			Shape.Kind = ELBShapeKind::Prop;
			Shape.Size = FVector::OneVector;
		}
		else if (Kind == TEXT("mounted"))
		{
			// 거치형 무기 — 설정 Kinds의 `Mounted`. 건물 위층에 두려면 `floor(n)`.
			Shape.Kind = ELBShapeKind::Actor;
			Shape.ActorKind = TEXT("Mounted");
			Shape.Size = FVector::ZeroVector;
		}
		else if (Kind == TEXT("base") || Kind == TEXT("objective") || Kind == TEXT("actor"))
		{
			Shape.Kind = ELBShapeKind::Actor;
			Shape.ActorKind = Kind == TEXT("base") ? FName(TEXT("Base")) : (Kind == TEXT("objective") ? FName(TEXT("Objective")) : NAME_None);
			Shape.Radius = Kind == TEXT("base") ? 4.0 : (Kind == TEXT("objective") ? 8.0 : 0.0);
			Shape.Size = FVector::ZeroVector;
		}
		else
		{
			Error(FString::Printf(TEXT("모르는 종류 `%s` (Level · Wall · Block · Cover · Platform · Building · Tower · Mounted · Base · Objective · Actor · Prop · Forest · NavZone · Mountains · Island)"), *Tokens[0]));
			continue;
		}

		for (int32 T = 1; T < Tokens.Num(); ++T)
		{
			const FString& Token = Tokens[T];
			FString Key, Args;
			TArray<double> Nums;
			if (LBParse::SplitCall(Token, Key, Args))
			{
				if (!LBParse::Numbers(Args, Nums))
				{
					Error(FString::Printf(TEXT("`%s`의 숫자를 못 읽었다"), *Token));
					continue;
				}
				if (Key == TEXT("at") && Nums.Num() >= 2)
				{
					Shape.Center = FVector2D(Nums[0], Nums[1]);
				}
				else if (Key == TEXT("size") && Nums.Num() >= 2)
				{
					Shape.Size.X = FMath::Max(0.05, Nums[0]);
					Shape.Size.Y = FMath::Max(0.05, Nums[1]);
					if (Nums.Num() >= 3)
					{
						Shape.Size.Z = FMath::Max(0.05, Nums[2]);
					}
					bHasSize = true;
				}
				else if (Key == TEXT("z"))
				{
					Shape.Z = Nums[0];
				}
				else if (Key == TEXT("h") || Key == TEXT("height"))
				{
					Shape.Size.Z = FMath::Max(0.05, Nums[0]);
				}
				else if (Key == TEXT("rot") || Key == TEXT("yaw"))
				{
					Shape.Yaw = Nums[0];
					Shape.bHasYaw = true;
				}
				else if (Key == TEXT("scale"))
				{
					Shape.Size = Nums.Num() >= 3 ? FVector(Nums[0], Nums[1], Nums[2]) : FVector(Nums[0]);
				}
				else if (Key == TEXT("radius"))
				{
					Shape.Radius = FMath::Max(0.1, Nums[0]);
				}
				else if (Shape.Kind == ELBShapeKind::Wall && Key == TEXT("hole") && Nums.Num() >= 2)
				{
					// hole(u, 폭[, 밑 높이, 높이]) — 밑 높이를 안 적으면 바닥부터(뚫린 틈), 높이를 안 적으면 1.4m(창 구멍 · 포탄 구멍).
					WallHoles.Add(FVector4(Nums[0], FMath::Max(0.2, Nums[1]), Nums.Num() >= 3 ? FMath::Max(0.0, Nums[2]) : 0.0,
						Nums.Num() >= 4 ? FMath::Max(0.2, Nums[3]) : 1.4));
				}
				else if (Shape.Kind == ELBShapeKind::Wall && Key == TEXT("broken"))
				{
					WallBroken = FMath::Clamp(Nums[0], 0.05, 0.95);
				}
				else if (Key == TEXT("dig"))
				{
					Shape.Dig = FMath::Clamp(Nums[0], 0.0, 60.0);
				}
				else if (Key == TEXT("floors"))
				{
					Building.Floors = FMath::Clamp(FMath::RoundToInt(Nums[0]), 1, 40);
				}
				else if (Key == TEXT("floorh") || Key == TEXT("floorheight"))
				{
					Building.FloorHeight = FMath::Clamp(Nums[0], 2.6, 8.0);
				}
				else if (bBuilding && Key == TEXT("shell"))
				{
					// 들어갈 수 없는 위층 껍데기(층 수, 대기열 91)
					Building.Exterior.ShellFloors = FMath::Clamp(FMath::RoundToInt(Nums[0]), 0, 60);
				}
				else if (bBuilding && Key == TEXT("yard"))
				{
					// 담까지 거리(m, 앞마당은 두 배) · 담 높이
					Building.Exterior.Yard = FMath::Clamp(Nums[0], 0.0, 20.0);
					if (Nums.Num() >= 2)
					{
						Building.Exterior.YardHeight = FMath::Clamp(Nums[1], 0.5, 4.0);
					}
				}
				else if (bBuilding && Key == TEXT("pitch"))
				{
					Building.Exterior.RoofPitch = FMath::Clamp(Nums[0], 8.0, 60.0);
				}
				else if (Key == TEXT("floor"))
				{
					// 건물 n층 바닥 높이(층 높이 3.5m 기준) — 거치형 무기 · 게임 액터를 위층에 둘 때.
					Shape.Z = FMath::Max(0.0, Nums[0]) * Building.FloorHeight;
				}
				else
				{
					Error(FString::Printf(TEXT("모르는 `%s(…)`"), *Key));
				}
				continue;
			}
			int32 Equals = INDEX_NONE;
			if (Token.FindChar(TEXT('='), Equals))
			{
				const FString Name = Token.Left(Equals);
				const FString Value = Token.RightChop(Equals + 1);
				const FString Lower = Name.ToLower();
				if (Lower == TEXT("team"))
				{
					Shape.Team = FCString::Atoi(*Value);
				}
				else if (Lower == TEXT("name"))
				{
					Shape.Name = Value;
				}
				else if (Lower == TEXT("mirrorname"))
				{
					Shape.MirrorName = Value;
				}
				else if (Lower == TEXT("mirrorteam"))
				{
					Shape.MirrorTeam = FCString::Atoi(*Value);
				}
				else if (Lower == TEXT("mat") || Lower == TEXT("material"))
				{
					Shape.Material = FName(*Value);
					Building.WallMaterial = Shape.Material;
				}
				else if (bBuilding && Lower == TEXT("door"))
				{
					Building.Doors = Value.ToLower() == TEXT("none") ? FString() : Value.ToLower();
				}
				else if (bBuilding && Lower == TEXT("roof") && Value.Equals(TEXT("access"), ESearchCase::IgnoreCase))
				{
					Building.bRoof = true;
					Building.bRoofAccess = true;
				}
				else if (bBuilding && Lower == TEXT("doortype"))
				{
					Building.DoorType = Value.ToLower();
				}
				else if (bBuilding && Lower == TEXT("doormat"))
				{
					Building.DoorMaterial = Value;
				}
				else if (bBuilding && Lower == TEXT("interiordoors"))
				{
					Building.bInteriorDoors = !(Value.Equals(TEXT("off"), ESearchCase::IgnoreCase) || Value.Equals(TEXT("false"), ESearchCase::IgnoreCase) || Value == TEXT("0"));
				}
				else if (bBuilding && Lower == TEXT("roofaccess"))
				{
					Building.bRoofAccess = !(Value.Equals(TEXT("off"), ESearchCase::IgnoreCase) || Value.Equals(TEXT("false"), ESearchCase::IgnoreCase) || Value == TEXT("0"));
				}
				else if (bBuilding && (Lower == TEXT("windows") || Lower == TEXT("roof")))
				{
					const bool bOn = !(Value.Equals(TEXT("off"), ESearchCase::IgnoreCase) || Value.Equals(TEXT("false"), ESearchCase::IgnoreCase) || Value == TEXT("0"));
					(Lower == TEXT("windows") ? Building.bWindows : Building.bRoof) = bOn;
				}
				else if (bBuilding && Lower == TEXT("floormat"))
				{
					Building.FloorMaterial = FName(*Value);
				}
				else if (bBuilding && Lower == TEXT("stairmat"))
				{
					Building.StairMaterial = FName(*Value);
				}
				else if (bBuilding && Lower == TEXT("roofmat"))
				{
					Building.RoofMaterial = FName(*Value);
				}
				else if (bBuilding && Lower == TEXT("trim"))
				{
					Building.bTrim = !(Value.Equals(TEXT("off"), ESearchCase::IgnoreCase) || Value.Equals(TEXT("false"), ESearchCase::IgnoreCase) || Value == TEXT("0"));
				}
				else if (bBuilding && Lower == TEXT("trimmat"))
				{
					Building.TrimMaterial = FName(*Value);
				}
				else if (bBuilding && Lower == TEXT("ledgemat"))
				{
					Building.LedgeMaterial = FName(*Value);
				}
				else if (bBuilding && Lower == TEXT("furnish"))
				{
					Building.Furnish = Value.ToLower();
				}
				else if (bBuilding && Lower == TEXT("lights"))
				{
					Building.bLights = !(Value.Equals(TEXT("off"), ESearchCase::IgnoreCase) || Value == TEXT("0"));
				}
				else if (bBuilding && Lower == TEXT("roofshape"))
				{
					// 지붕 모양(대기열 91) — flat · gable · hip · arch · parapet
					const FString Shape2 = Value.ToLower();
					if (Shape2 == TEXT("flat"))
					{
						Building.Exterior.Roof.Reset();
					}
					else if (Shape2 == TEXT("gable") || Shape2 == TEXT("hip") || Shape2 == TEXT("arch") || Shape2 == TEXT("parapet"))
					{
						Building.Exterior.Roof = Shape2;
					}
					else
					{
						Error(FString::Printf(TEXT("roofshape는 flat · gable · hip · arch · parapet 중 하나다(`%s`)"), *Value));
					}
				}
				else if (bBuilding && Lower == TEXT("pilotis"))
				{
					Building.Exterior.Pilotis = (Value.Equals(TEXT("off"), ESearchCase::IgnoreCase) || Value == TEXT("0")) ? 0.0 : 1.0;
				}
				else if (bBuilding && Lower == TEXT("ceilmat"))
				{
					Building.CeilingMaterial = Value.Equals(TEXT("none"), ESearchCase::IgnoreCase) ? NAME_None : FName(*Value);
				}
				else if (bBuilding && Lower == TEXT("type"))
				{
					// 줄을 읽기 전에 이미 넣었다(아래 `type=` 먼저 보기) — 여기서는 모르는 이름만 알린다
					LBFurnish::FTypeDefaults Unused;
					if (!LBFurnish::TypeDefaults(Value.ToLower(), Unused))
					{
						Error(FString::Printf(TEXT("모르는 type=%s (%s)"), *Value, *LBFurnish::KnownTypes()));
					}
				}
				else
				{
					// 모르는 이름=값은 게임 액터의 속성이다(`bBlockWhenEnemyNear=false`).
					Shape.Props.Add(Name, Value);
				}
				continue;
			}
			const FString Word = Token.ToLower();
			if (Word == TEXT("nomirror"))
			{
				Shape.bNoMirror = true;
			}
			else if (Word == TEXT("ground"))
			{
				Shape.bGround = true;
			}
			else if (Word == TEXT("absz"))
			{
				Shape.bAbsoluteZ = true;
			}
			else if (Shape.Kind == ELBShapeKind::Wall && Word == TEXT("ruin"))
			{
				WallBroken = 0.35;
			}
			else if (Shape.Kind == ELBShapeKind::CoverLow && Word == TEXT("low"))
			{
				Shape.Kind = ELBShapeKind::CoverLow;
				Shape.Size.Z = 1.1;
			}
			else if ((Shape.Kind == ELBShapeKind::CoverLow || Shape.Kind == ELBShapeKind::CoverHigh) && Word == TEXT("high"))
			{
				Shape.Kind = ELBShapeKind::CoverHigh;
				Shape.Size.Z = 3.0;
			}
			else if ((Shape.Kind == ELBShapeKind::Actor || Shape.Kind == ELBShapeKind::Prop) && Shape.ActorKind.IsNone())
			{
				// `Actor Crate …` · `Prop Sandbags …` — 첫 낱말이 설정의 종류 이름이다.
				Shape.ActorKind = FName(*Token);
			}
			else if (Shape.Name.IsEmpty())
			{
				// `Objective A …` — 첫 낱말이 이름이다.
				Shape.Name = Token;
			}
			else
			{
				Error(FString::Printf(TEXT("무엇인지 모르는 `%s`"), *Token));
			}
		}
		if (Shape.Kind == ELBShapeKind::Actor && Shape.ActorKind.IsNone())
		{
			Error(TEXT("`Actor` 뒤에 종류 이름이 없다(설정의 Kinds에 적은 이름)"));
			continue;
		}
		if (Shape.Kind == ELBShapeKind::Prop && Shape.ActorKind.IsNone())
		{
			Error(TEXT("`Prop` 뒤에 소품 이름이 없다(설정의 Props에 적은 이름)"));
			continue;
		}
		if (!bBuilding && (Shape.Kind == ELBShapeKind::Wall || Shape.Kind == ELBShapeKind::Block || Shape.Kind == ELBShapeKind::Platform) && !bHasSize)
		{
			Error(TEXT("크기(`size(가로,세로[,높이])`)가 없다 — 기본 크기로 세운다"));
		}
		// 본진은 방향을 안 적으면 맵 가운데를 본다 — 나오자마자 벽을 보고 서면 방향을 다시 잡아야 한다.
		if (Shape.Kind == ELBShapeKind::Actor && Shape.ActorKind == TEXT("Base") && !Shape.bHasYaw && !Shape.Center.IsNearlyZero())
		{
			Shape.Yaw = FMath::RadiansToDegrees(FMath::Atan2(-Shape.Center.Y, -Shape.Center.X));
		}
		if (bBuilding)
		{
			if (!bHasSize)
			{
				Error(TEXT("건물 크기(`size(가로,세로)`)가 없다 — 10×8m로 세운다"));
			}
			PendingBuildings.Emplace(Shape, Building);
			continue;
		}
		/**
		 * **무너진 벽 · 구멍 난 벽**(대기열 33 — "부서진 모양은 엄폐가 바뀌므로 검사가 알아야 한다"). 벽 하나를 **상자 여러 개로 쪼개** 펼친다 — 검사
		 * (`LB.Check` 시야선 · 엄폐 · 공정성)도 세우기도 같은 상자 목록을 보니 따로 가르칠 것이 없다. 벽을 따라 기둥 칸으로 자르고(무너진 벽은 0.6 ~ 1.4m,
		 * 구멍 가장자리에서도), 칸마다 [0, 윗선]에서 구멍을 빼고 남는 토막을 세운다. 윗선은 줄 번호를 씨앗으로 굴린다(다시 세워도 같은 모양 · 대칭은 그대로
		 * 거울). 갓돌 · 기둥 장식은 안 두른다 — 무너진 위에 갓돌이 떠 있으면 거짓말이다.
		 */
		if (Shape.Kind == ELBShapeKind::Wall && (WallHoles.Num() > 0 || WallBroken > 0.0))
		{
			const double Len = Shape.Size.X, H = Shape.Size.Z;
			FRandomStream Rng(LineNo * 7919 + 17);
			TArray<double> Cuts = { -Len * 0.5, Len * 0.5 };
			for (const FVector4& Hole : WallHoles)
			{
				Cuts.Add(FMath::Clamp(Hole.X - Hole.Y * 0.5, -Len * 0.5, Len * 0.5));
				Cuts.Add(FMath::Clamp(Hole.X + Hole.Y * 0.5, -Len * 0.5, Len * 0.5));
			}
			if (WallBroken > 0.0)
			{
				for (double U = -Len * 0.5 + Rng.FRandRange(0.6, 1.4); U < Len * 0.5 - 0.3; U += Rng.FRandRange(0.6, 1.4))
				{
					Cuts.Add(U);
				}
			}
			Cuts.Sort();
			const double Cos = FMath::Cos(FMath::DegreesToRadians(Shape.Yaw)), Sin = FMath::Sin(FMath::DegreesToRadians(Shape.Yaw));
			for (int32 C = 0; C + 1 < Cuts.Num(); ++C)
			{
				const double A = Cuts[C], B = Cuts[C + 1];
				if (B - A < 0.05)
				{
					continue;
				}
				const double Mid = (A + B) * 0.5;
				// 무너진 윗선 — 양 끝은 높게 남기는 쪽으로(끝까지 무너진 벽은 잔해지 벽이 아니다).
				double Top = H;
				if (WallBroken > 0.0)
				{
					const double EdgeBias = FMath::Abs(Mid) / FMath::Max(0.1, Len * 0.5);
					Top = H * FMath::Lerp(Rng.FRandRange(WallBroken, 1.0), 1.0, 0.35 * EdgeBias * EdgeBias);
				}
				// [0, Top]에서 이 칸을 덮는 구멍을 뺀다.
				TArray<TPair<double, double>> Solid = { { 0.0, Top } };
				for (const FVector4& Hole : WallHoles)
				{
					if (Mid <= Hole.X - Hole.Y * 0.5 || Mid >= Hole.X + Hole.Y * 0.5)
					{
						continue;
					}
					TArray<TPair<double, double>> Next;
					for (const TPair<double, double>& Seg : Solid)
					{
						if (Seg.Key < Hole.Z)
						{
							Next.Add({ Seg.Key, FMath::Min(Seg.Value, Hole.Z) });
						}
						if (Seg.Value > Hole.Z + Hole.W)
						{
							Next.Add({ FMath::Max(Seg.Key, Hole.Z + Hole.W), Seg.Value });
						}
					}
					Solid = MoveTemp(Next);
				}
				for (const TPair<double, double>& Seg : Solid)
				{
					if (Seg.Value - Seg.Key < 0.08)
					{
						continue;
					}
					FLBShape Piece = Shape;
					Piece.Center = Shape.Center + FVector2D(Cos * Mid, Sin * Mid);
					Piece.Size = FVector(B - A, Shape.Size.Y, Seg.Value - Seg.Key);
					Piece.Z = Shape.Z + Seg.Key;
					Authored.Add(Piece);
				}
			}
			continue;
		}
		Authored.Add(Shape);
		// 장식도 원본 옆에 두어 대칭이 같이 펼친다(양 편의 담이 똑같이 생긴다).
		if (Out.bDress)
		{
			LBWallTrim::Emit(Shape, 4.0, Authored);
		}
	}

	if (!bHeader)
	{
		OutErrors.Add(TEXT("`Level 이름 size(가로,세로)` 줄이 없다 — 60×40m로 친다"));
	}

	/**
	 * **건물 펼치기 — 다른 것을 다 읽은 뒤에**(203 "문을 열면 벽이 있다"). 문 바깥이 벽 · 덩어리 · 엄폐 · 다른 건물 · 울타리로 막혔으면 문을 옆으로
	 * 옮기거나 뺀다(`LBBuilding::Expand`). 줄 차례대로 펼치면 뒤에 적은 벽 · 건물을 못 봤다. 대칭 맵은 거울 쪽 것도 본다 — 축 가까운 건물은 제 거울
	 * 짝과 마주 본다. 거울 짝은 펼친 결과를 그대로 거울로 옮기니(아래) 양 편 문 자리가 같다.
	 */
	if (PendingBuildings.Num() > 0)
	{
		TArray<FLBShape> Around;
		TArray<int32> AroundOwner;
		auto AddAround = [&](const FLBShape& Shape, int32 Owner)
		{
			Around.Add(Shape);
			AroundOwner.Add(Owner);
			if (!Out.Mirror.IsEmpty() && !Shape.bNoMirror)
			{
				const FLBShape Mirrored = LBParse::MirrorOf(Shape, Out.Mirror);
				// 축 위의 것은 하나만 선다 — 제 거울 짝을 벽으로 치면 안 된다. 거울 짝은 자기 것이라도 남이다(마주 보는 두 집).
				if (!Mirrored.Center.Equals(Shape.Center, 0.01))
				{
					Around.Add(Mirrored);
					AroundOwner.Add(INDEX_NONE);
				}
			}
		};
		for (const FLBShape& Shape : Authored)
		{
			if (Shape.IsGeometry())
			{
				AddAround(Shape, INDEX_NONE);
			}
		}
		for (int32 Index = 0; Index < PendingBuildings.Num(); ++Index)
		{
			FLBShape Footprint = PendingBuildings[Index].Key;
			Footprint.Size.Z = (PendingBuildings[Index].Value.Floors + PendingBuildings[Index].Value.Exterior.ShellFloors + (PendingBuildings[Index].Value.Exterior.Pilotis > 0.0 ? 1 : 0))
				* PendingBuildings[Index].Value.FloorHeight;
			AddAround(Footprint, Index);
		}
		if (Out.WallHeight > 0.0)
		{
			for (int32 Side = 0; Side < 4; ++Side)
			{
				FLBShape Fence;
				Fence.Kind = ELBShapeKind::Wall;
				Fence.Center = Side < 2 ? FVector2D(Side == 0 ? Out.Size.X * 0.5 : -Out.Size.X * 0.5, 0.0) : FVector2D(0.0, Side == 2 ? Out.Size.Y * 0.5 : -Out.Size.Y * 0.5);
				Fence.Size = Side < 2 ? FVector(Out.WallThickness, Out.Size.Y, Out.WallHeight) : FVector(Out.Size.X, Out.WallThickness, Out.WallHeight);
				Fence.bNoMirror = true;
				AddAround(Fence, INDEX_NONE);
			}
		}
		for (int32 Index = 0; Index < PendingBuildings.Num(); ++Index)
		{
			TArray<FLBShape> Others;
			Others.Reserve(Around.Num());
			for (int32 A = 0; A < Around.Num(); ++A)
			{
				if (AroundOwner[A] != Index)
				{
					Others.Add(Around[A]);
				}
			}
			const int32 FirstPiece = Authored.Num();
			/**
			 * **필로티**(대기열 91) — 뿌리를 한 층 높이 올려 펼친다(1층이 기둥 · 주차장). 바깥 문은 허공에 나므로 없앤다 — 땅에서 오르는 계단실 입구는
			 * 겉모습(`LBExterior`)이 낸다.
			 */
			if (PendingBuildings[Index].Value.Exterior.Pilotis > 0.0)
			{
				FLBShape Raised = PendingBuildings[Index].Key;
				LBBuilding::FParams Params = PendingBuildings[Index].Value;
				Raised.Z += Params.FloorHeight;
				Params.Doors.Reset();
				LBBuilding::Expand(Raised, Params, Authored, OutErrors, Others);
			}
			else
			{
				LBBuilding::Expand(PendingBuildings[Index].Key, PendingBuildings[Index].Value, Authored, OutErrors, Others);
			}
			/**
			 * **대칭선 위의 건물은 조각도 거울로 옮기지 않는다**(203 — 2026-10-06 `LB.Check`). 건물 자리는 축 위라 한 채만 서는데, 펼친 조각(벽 · 계단 ·
			 * 칸막이 · 가구)은 저마다 축 밖에 있어 하나씩 거울 짝이 생겼다 — 한 건물 안에 거울 계단 · 벽이 한 벌 더 서서 문을 열면 벽이고 계단 위에
			 * 거울 계단 · 칸막이가 있었다(Farmland 가운데 창고: 문 앞 12곳 · 계단 17곳이 전부 거울 짝).
			 */
			if (!Out.Mirror.IsEmpty() && LBParse::MirrorOf(PendingBuildings[Index].Key, Out.Mirror).Center.Equals(PendingBuildings[Index].Key.Center, 0.01))
			{
				for (int32 Piece = FirstPiece; Piece < Authored.Num(); ++Piece)
				{
					Authored[Piece].bNoMirror = true;
				}
			}
		}
	}

	// 대칭을 펼친다. 축 위(자기 자신과 겹치는 자리)에 놓인 것은 하나만.
	for (const FLBShape& Shape : Authored)
	{
		Out.Shapes.Add(Shape);
		if (Out.Mirror.IsEmpty() || Shape.bNoMirror)
		{
			continue;
		}
		const FLBShape Mirrored = LBParse::MirrorOf(Shape, Out.Mirror);
		if (!Mirrored.Center.Equals(Shape.Center, 0.01))
		{
			Out.Shapes.Add(Mirrored);
		}
	}

	// 울타리 넷.
	if (Out.WallHeight > 0.0)
	{
		const double HalfX = Out.Size.X * 0.5;
		const double HalfY = Out.Size.Y * 0.5;
		const double T = Out.WallThickness;
		const FVector2D Centers[4] = { FVector2D(HalfX, 0.0), FVector2D(-HalfX, 0.0), FVector2D(0.0, HalfY), FVector2D(0.0, -HalfY) };
		const FVector Sizes[4] = { FVector(T, Out.Size.Y + T, Out.WallHeight), FVector(T, Out.Size.Y + T, Out.WallHeight),
			FVector(Out.Size.X + T, T, Out.WallHeight), FVector(Out.Size.X + T, T, Out.WallHeight) };
		for (int32 Side = 0; Side < 4; ++Side)
		{
			FLBShape Wall;
			Wall.Kind = ELBShapeKind::Wall;
			Wall.Center = Centers[Side];
			Wall.Size = Sizes[Side];
			Wall.bInvisible = Out.bOpenBounds;
			Out.Shapes.Add(Wall);
			// 울타리는 길어서 기둥을 성기게(6m) — 1km 맵 한 변에 기둥 170개면 인스턴스로 싸다.
			if (Out.bDress && !Out.bOpenBounds)
			{
				LBWallTrim::Emit(Wall, 6.0, Out.Shapes);
			}
		}
	}
	// 거리 — 대칭 · 울타리까지 다 펼친 뒤에(축을 건너는 길의 교차로 · 울타리 앞에서 끊기는 인도를 알아야 한다)
	if (Out.bStreets)
	{
		LBStreets::Expand(Out, OutErrors);
	}
	return OutErrors.Num() == 0;
}
