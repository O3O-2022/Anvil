// Forge · LevelBuilder — 포장길을 거리로(`Level … streets=on`, 대기열 90 — 사용자 "도로 퀄리티가 아쉬워 인도도 없고 신호등도 없고 유령도시 같다").
//
// 왜 스펙을 펼칠 때(Parse 끝) 하나: 인도는 판, 칠은 장식 상자, 기둥 · 차는 소품이라 **이미 있는 세우기가 그대로 그린다**(같은 재질 · 같은 소품은 인스턴스
// 하나 — 그리기 호출이 종류 수만큼만 는다). 검사(`LB.Check`) · 내비 · 지형 누르기도 새 규칙 없이 인도를 본다. 판에서 따로 세우면 손님 · 검사 · 굳힌 맵이
// 저마다 다시 짜야 했다.
//
// 대칭: 대칭까지 펼친 길 위에서 돈다(축을 건너는 길 · 축 위 길도 교차로를 안다). 고르기(차 · 정류장 자리)의 씨앗은 **자리와 그 거울 자리 중 앞선 것**이라
// 거울 짝 길에서도 같은 답이 나온다 — 차는 엄폐라 양 편이 같아야 한다.

#include "LevelBuilderStreets.h"

#include "LevelBuilderSettings.h"
#include "Math/RandomStream.h"
#include "Misc/PackageName.h"

DEFINE_LOG_CATEGORY_STATIC(LogLBStreets, Log, All);

namespace LBStreets
{
namespace
{
	enum class EClass : uint8 { None, Alley, Local, Main };

	/**
	 * 등급마다 — 인도 폭(m) · 가로등 간격(m) · 신호등 · 칠(횡단보도 · 선) · 세운 차 비율. 숫자는 한국 · 유럽 시가지 기준: 큰길 인도 3m · 가로등 25 ~ 30m,
	 * 이면도로 2m · 35m 엇갈려, 골목은 인도 · 칠 없음. 차는 큰길 22%(이면도로보다 적게 — 큰길은 주차 금지 구간이 많다).
	 */
	struct FRule
	{
		double Sidewalk = 0.0;
		double LampEvery = 0.0;
		bool bLights = false;
		bool bPaint = false;
		double Parking = 0.0;
	};

	FRule RuleOf(EClass Class)
	{
		switch (Class)
		{
			case EClass::Main: return { 3.0, 28.0, true, true, 0.22 };
			case EClass::Local: return { 2.0, 36.0, true, true, 0.3 };
			case EClass::Alley: return { 0.0, 0.0, false, false, 0.0 };
			default: return {};
		}
	}

	/** 바닥에 놓인 네모(길 · 인도 · 막는 것) — 미터, 회전한 상자. */
	struct FBox2
	{
		FVector2D C = FVector2D::ZeroVector;
		FVector2D Ax = FVector2D(1.0, 0.0);
		FVector2D Ay = FVector2D(0.0, 1.0);
		double Hx = 0.5, Hy = 0.5;
		/** 길(내 길이 아닌 것) · 인도(앞 차례 길이 깐 것) · 막는 것. */
		enum EKind : uint8 { Solid, Road, Walk } Kind = Solid;
		/** 길 · 인도면 그 길 번호. −2 = 본진 · 탈것 둘레(소품만 비키고 인도는 깐다). */
		int32 RoadIndex = INDEX_NONE;

		double Radius() const { return FMath::Sqrt(Hx * Hx + Hy * Hy); }
		void Corners(FVector2D Out[4]) const
		{
			Out[0] = C - Ax * Hx - Ay * Hy;
			Out[1] = C + Ax * Hx - Ay * Hy;
			Out[2] = C + Ax * Hx + Ay * Hy;
			Out[3] = C - Ax * Hx + Ay * Hy;
		}
		bool Contains(const FVector2D& P, double Margin) const
		{
			const FVector2D D = P - C;
			return FMath::Abs(FVector2D::DotProduct(D, Ax)) <= Hx + Margin && FMath::Abs(FVector2D::DotProduct(D, Ay)) <= Hy + Margin;
		}
	};

	FBox2 BoxOf(const FLBShape& Shape)
	{
		FBox2 B;
		const double Rad = FMath::DegreesToRadians(Shape.Yaw);
		B.C = Shape.Center;
		B.Ax = FVector2D(FMath::Cos(Rad), FMath::Sin(Rad));
		B.Ay = FVector2D(-B.Ax.Y, B.Ax.X);
		B.Hx = Shape.Size.X * 0.5;
		B.Hy = Shape.Size.Y * 0.5;
		return B;
	}

	struct FCrossing
	{
		/** 내 길 위에서 그 길이 차지하는 구간(u). */
		double A = 0.0, B = 0.0;
		int32 Other = INDEX_NONE;
	};

	struct FRoad
	{
		int32 Shape = INDEX_NONE;
		int32 Line = 0;
		FVector2D C, U, V;
		double HalfLen = 0.0, HalfWid = 0.0, Z = 0.0, Top = 0.0;
		EClass Class = EClass::None;
		FRule Rule;
		TArray<FCrossing> Crossings;
		/** 인도가 놓인 구간 — 옆(0 = −V, 1 = +V)마다. */
		TArray<FVector2D> Walk[2];

		FVector2D At(double UU, double VV) const { return C + U * UU + V * VV; }
		double YawAlong() const { return FMath::RadiansToDegrees(FMath::Atan2(U.Y, U.X)); }
		/** 교차로(구간 ± `Pad`) 안인가. */
		bool NearCrossing(double UU, double Pad) const
		{
			for (const FCrossing& X : Crossings)
			{
				if (UU > X.A - Pad && UU < X.B + Pad)
				{
					return true;
				}
			}
			return false;
		}
		bool OnWalk(int32 Side, double U0, double U1) const
		{
			for (const FVector2D& Seg : Walk[Side])
			{
				if (U0 >= Seg.X && U1 <= Seg.Y)
				{
					return true;
				}
			}
			return false;
		}
	};

	/**
	 * 길 틀에서 볼록 사각형을 `V0 ≤ v ≤ V1` 띠로 자른 뒤 u 범위. 인도 띠 · 길 띠가 다른 상자와 겹치는 정확한 구간이다 — 1m마다 찍어 보면 인도 끝이
	 * 교차로 가장자리에서 최대 1m 모자라 풀이 비쳤다.
	 */
	bool BandRange(const FRoad& Road, const FBox2& Box, double V0, double V1, double& OutU0, double& OutU1)
	{
		FVector2D World[4];
		Box.Corners(World);
		TArray<FVector2D, TInlineAllocator<12>> Poly;
		for (const FVector2D& P : World)
		{
			const FVector2D D = P - Road.C;
			Poly.Add(FVector2D(FVector2D::DotProduct(D, Road.U), FVector2D::DotProduct(D, Road.V)));
		}
		// 두 반평면(v ≥ V0, v ≤ V1)으로 자른다(서덜랜드–호지먼).
		for (int32 Pass = 0; Pass < 2 && Poly.Num() > 0; ++Pass)
		{
			TArray<FVector2D, TInlineAllocator<12>> Next;
			for (int32 I = 0; I < Poly.Num(); ++I)
			{
				const FVector2D P = Poly[I];
				const FVector2D Q = Poly[(I + 1) % Poly.Num()];
				const double DP = Pass == 0 ? P.Y - V0 : V1 - P.Y;
				const double DQ = Pass == 0 ? Q.Y - V0 : V1 - Q.Y;
				if (DP >= 0.0)
				{
					Next.Add(P);
				}
				if ((DP >= 0.0) != (DQ >= 0.0))
				{
					Next.Add(P + (Q - P) * (DP / (DP - DQ)));
				}
			}
			Poly = MoveTemp(Next);
		}
		if (Poly.Num() < 2)
		{
			return false;
		}
		OutU0 = TNumericLimits<double>::Max();
		OutU1 = TNumericLimits<double>::Lowest();
		for (const FVector2D& P : Poly)
		{
			OutU0 = FMath::Min(OutU0, P.X);
			OutU1 = FMath::Max(OutU1, P.X);
		}
		return OutU1 - OutU0 > 0.01;
	}

	/** [Lo, Hi]에서 막힌 구간을 빼고 `MinLen`보다 긴 토막만. */
	TArray<FVector2D> Subtract(double Lo, double Hi, TArray<FVector2D> Cuts, double MinLen)
	{
		Cuts.Sort([](const FVector2D& L, const FVector2D& R) { return L.X < R.X; });
		TArray<FVector2D> Free;
		double Cursor = Lo;
		for (const FVector2D& Cut : Cuts)
		{
			if (Cut.X > Cursor)
			{
				Free.Add(FVector2D(Cursor, FMath::Min(Cut.X, Hi)));
			}
			Cursor = FMath::Max(Cursor, Cut.Y);
			if (Cursor >= Hi)
			{
				break;
			}
		}
		if (Cursor < Hi)
		{
			Free.Add(FVector2D(Cursor, Hi));
		}
		Free.RemoveAll([MinLen](const FVector2D& Seg) { return Seg.Y - Seg.X < MinLen; });
		return Free;
	}

	/** 자리와 그 거울 자리 중 앞선 것으로 씨앗 — 거울 짝 길에서도 같은 고르기. 0.5m 칸으로 반올림(거울 계산의 부동소수 오차). */
	double Chance(const FVector2D& P, const FString& Mirror, uint32 Salt)
	{
		FVector2D Q = P;
		if (!Mirror.IsEmpty())
		{
			const FVector2D M = Mirror == TEXT("x") ? FVector2D(-P.X, P.Y) : (Mirror == TEXT("y") ? FVector2D(P.X, -P.Y) : -P);
			if (M.X < Q.X - 0.25 || (FMath::Abs(M.X - Q.X) <= 0.25 && M.Y < Q.Y))
			{
				Q = M;
			}
		}
		const uint32 Hash = HashCombine(HashCombine(GetTypeHash(FMath::RoundToInt(Q.X * 2.0)), GetTypeHash(FMath::RoundToInt(Q.Y * 2.0))), GetTypeHash(Salt));
		return FRandomStream(static_cast<int32>(Hash)).FRand();
	}

	EClass ParseClass(const FString& Text)
	{
		if (Text.Equals(TEXT("main"), ESearchCase::IgnoreCase)) { return EClass::Main; }
		if (Text.Equals(TEXT("local"), ESearchCase::IgnoreCase)) { return EClass::Local; }
		if (Text.Equals(TEXT("alley"), ESearchCase::IgnoreCase)) { return EClass::Alley; }
		return EClass::None;
	}

	/** 소품 메쉬가 정말 있나 — 없으면(콘텐츠 없는 기계) 기본 도형으로 대신 세운다. 판마다 한 번 묻는다. */
	struct FPropCheck
	{
		TMap<FName, bool> Cache;
		bool Has(FName Name)
		{
			if (const bool* Found = Cache.Find(Name))
			{
				return *Found;
			}
			const FLBPropMapping* Mapping = GetDefault<ULevelBuilderSettings>()->FindProp(Name);
			const bool bHas = Mapping && !Mapping->Mesh.IsNull() && FPackageName::DoesPackageExist(Mapping->Mesh.ToSoftObjectPath().GetLongPackageName());
			Cache.Add(Name, bHas);
			return bHas;
		}
	};
}

void Expand(FLBLevelSpec& Spec, TArray<FString>& OutErrors)
{
	// ------------------------------------------------------------------ 길 · 막는 것 모으기
	TArray<FRoad> Roads;
	TArray<FBox2> Boxes;
	for (int32 Index = 0; Index < Spec.Shapes.Num(); ++Index)
	{
		const FLBShape& Shape = Spec.Shapes[Index];
		const bool bRoad = Shape.Kind == ELBShapeKind::Platform && Shape.Z < 0.5 && Shape.Size.Z < 0.25 && Shape.Material == TEXT("Asphalt") && !Shape.bInvisible;
		if (bRoad)
		{
			FRoad Road;
			Road.Shape = Index;
			Road.Line = Shape.Line;
			const FBox2 B = BoxOf(Shape);
			const bool bAlongX = Shape.Size.X >= Shape.Size.Y;
			Road.C = Shape.Center;
			Road.U = bAlongX ? B.Ax : B.Ay;
			Road.V = FVector2D(-Road.U.Y, Road.U.X);
			Road.HalfLen = (bAlongX ? Shape.Size.X : Shape.Size.Y) * 0.5;
			Road.HalfWid = (bAlongX ? Shape.Size.Y : Shape.Size.X) * 0.5;
			Road.Z = Shape.Z;
			Road.Top = Shape.Top();
			const FString ClassText = Shape.Props.FindRef(TEXT("class"));
			const double Width = Road.HalfWid * 2.0;
			// 네모난 판(주차장 · 광장)과 너무 좁거나 넓은 판(활주로)은 길이 아니다
			if (!ClassText.IsEmpty())
			{
				Road.Class = ParseClass(ClassText);
				if (Road.Class == EClass::None && !ClassText.Equals(TEXT("none"), ESearchCase::IgnoreCase))
				{
					OutErrors.Add(FString::Printf(TEXT("%d째 줄: 모르는 class=%s (main · local · alley · none)"), Shape.Line, *ClassText));
				}
			}
			else if (Road.HalfLen >= Road.HalfWid * 1.5 && Width >= 3.0 && Width <= 30.0)
			{
				Road.Class = Width >= 12.0 ? EClass::Main : (Width >= 6.5 ? EClass::Local : EClass::Alley);
			}
			Road.Rule = RuleOf(Road.Class);
			if (Shape.Props.Contains(TEXT("sidewalk")))
			{
				Road.Rule.Sidewalk = FMath::Clamp(FCString::Atod(*Shape.Props.FindRef(TEXT("sidewalk"))), 0.0, 8.0);
			}
			if (Shape.Props.Contains(TEXT("parking")))
			{
				Road.Rule.Parking = FMath::Clamp(FCString::Atod(*Shape.Props.FindRef(TEXT("parking"))), 0.0, 1.0);
			}
			if (Shape.Props.FindRef(TEXT("lights")).Equals(TEXT("off"), ESearchCase::IgnoreCase))
			{
				Road.Rule.bLights = false;
			}
			FBox2 RoadBox = B;
			RoadBox.Kind = FBox2::Road;
			RoadBox.RoadIndex = Roads.Num();
			Boxes.Add(RoadBox);
			Roads.Add(MoveTemp(Road));
			continue;
		}
		// 막는 것 — 땅 위 2m 밑에 걸친 모양(건물 바닥 · 벽 · 덩어리 · 엄폐 · 다른 판). 윗층 판 · 다리 밑으로는 인도가 지나간다
		if (Shape.IsGeometry() && Shape.Z < 2.0)
		{
			Boxes.Add(BoxOf(Shape));
		}
		else if (Shape.Kind == ELBShapeKind::Actor && Shape.ActorKind != TEXT("Objective"))
		{
			// 본진 · 탈것 · 거치 무기 · 문 둘레 — 차 · 정류장을 그 위에 두지 않는다(나오는 자리가 막혔다)
			FBox2 B;
			B.C = Shape.Center;
			const double Half = Shape.ActorKind == TEXT("Base") ? Shape.Radius + 8.0 : (Shape.ActorKind == TEXT("Door") ? 1.2 : 5.0);
			B.Hx = B.Hy = Half;
			B.Kind = FBox2::Solid;
			B.RoadIndex = -2;
			Boxes.Add(B);
		}
	}
	int32 Streets = 0;
	for (const FRoad& Road : Roads)
	{
		Streets += Road.Class != EClass::None ? 1 : 0;
	}
	if (Streets == 0)
	{
		OutErrors.Add(TEXT("streets=on인데 거리로 볼 포장길(`Platform … mat=Asphalt`, 높이 0.25m 밑, 길쭉한 판)이 없다"));
		return;
	}

	// 32m 칸 통 — 수백 길 · 수만 모양 맵에서 길마다 모양 전부를 훑지 않게
	constexpr double CellM = 32.0;
	TMap<FIntPoint, TArray<int32>> Cells;
	auto AddToCells = [&Cells](const FBox2& Box, int32 BoxIndex)
	{
		const double R = Box.Radius();
		for (int32 Y = FMath::FloorToInt((Box.C.Y - R) / CellM); Y <= FMath::FloorToInt((Box.C.Y + R) / CellM); ++Y)
		{
			for (int32 X = FMath::FloorToInt((Box.C.X - R) / CellM); X <= FMath::FloorToInt((Box.C.X + R) / CellM); ++X)
			{
				Cells.FindOrAdd(FIntPoint(X, Y)).Add(BoxIndex);
			}
		}
	};
	for (int32 I = 0; I < Boxes.Num(); ++I)
	{
		AddToCells(Boxes[I], I);
	}
	auto Near = [&Cells](const FVector2D& Center, double Radius)
	{
		TSet<int32> Found;
		for (int32 Y = FMath::FloorToInt((Center.Y - Radius) / CellM); Y <= FMath::FloorToInt((Center.Y + Radius) / CellM); ++Y)
		{
			for (int32 X = FMath::FloorToInt((Center.X - Radius) / CellM); X <= FMath::FloorToInt((Center.X + Radius) / CellM); ++X)
			{
				if (const TArray<int32>* List = Cells.Find(FIntPoint(X, Y)))
				{
					Found.Append(*List);
				}
			}
		}
		return Found.Array();
	};

	// ------------------------------------------------------------------ 교차로 — 다른 길이 내 길 띠에서 차지하는 구간
	for (int32 R = 0; R < Roads.Num(); ++R)
	{
		FRoad& Road = Roads[R];
		if (Road.Class == EClass::None)
		{
			continue;
		}
		for (int32 BoxIndex : Near(Road.C, Road.HalfLen + Road.HalfWid + 1.0))
		{
			const FBox2& Box = Boxes[BoxIndex];
			if (Box.Kind != FBox2::Road || Box.RoadIndex == R || Roads[Box.RoadIndex].Class == EClass::None)
			{
				continue;
			}
			FCrossing X;
			if (BandRange(Road, Box, -Road.HalfWid, Road.HalfWid, X.A, X.B))
			{
				X.Other = Box.RoadIndex;
				Road.Crossings.Add(X);
			}
		}
	}

	// ------------------------------------------------------------------ 내보낼 것
	TArray<FLBShape> Out;
	FPropCheck Props;
	TMap<FName, int32> Counts;
	double WalkMeters = 0.0;
	const FString& Mirror = Spec.Mirror;
	auto AddShape = [&Out](ELBShapeKind Kind, const FRoad& Road, const FVector2D& Center, double Yaw, const FVector& Size, double Z, FName Material)
	{
		FLBShape S;
		S.Kind = Kind;
		S.Center = Center;
		S.Yaw = Yaw;
		S.bHasYaw = true;
		S.Size = Size;
		S.Z = Z;
		S.Material = Material;
		S.Line = Road.Line;
		S.bNoMirror = true;
		Out.Add(S);
	};
	/**
	 * 소품 하나 — 메쉬가 없으면(콘텐츠 없는 기계 · 아직 안 가져온 소품) 기본 도형으로: 기둥 · 판은 장식 상자(부딪히지 않음), 차는 덩어리(엄폐는 남는다).
	 * 차가 사라지면 엄폐가 사라져 맵 모양이 기계마다 달라진다.
	 */
	auto AddProp = [&](FName Name, const FRoad& Road, const FVector2D& At, double Yaw, double Z)
	{
		Counts.FindOrAdd(Name)++;
		if (Props.Has(Name))
		{
			FLBShape S;
			S.Kind = ELBShapeKind::Prop;
			S.ActorKind = Name;
			S.Center = At;
			S.Yaw = Yaw;
			S.bHasYaw = true;
			S.Size = FVector(1.0);
			S.Z = Z;
			S.Line = Road.Line;
			S.bNoMirror = true;
			Out.Add(S);
			return;
		}
		const FString Text = Name.ToString();
		const double Rad = FMath::DegreesToRadians(Yaw);
		const FVector2D Fwd(FMath::Cos(Rad), FMath::Sin(Rad));
		if (Text.StartsWith(TEXT("ParkedCar")))
		{
			AddShape(ELBShapeKind::Block, Road, At, Yaw, FVector(4.4, 1.8, 1.4), Z, TEXT("Metal"));
		}
		else if (Text == TEXT("TrafficLight") || Text == TEXT("StreetLamp"))
		{
			const double Reach = Text == TEXT("TrafficLight") ? 4.6 : 1.4;
			const double H = Text == TEXT("TrafficLight") ? 5.6 : 6.0;
			AddShape(ELBShapeKind::Trim, Road, At, Yaw, FVector(0.18, 0.18, H), Z, TEXT("Metal"));
			AddShape(ELBShapeKind::Trim, Road, At + Fwd * (Reach * 0.5), Yaw, FVector(Reach, 0.12, 0.12), Z + H - 0.2, TEXT("Metal"));
		}
		else if (Text.StartsWith(TEXT("Sign")))
		{
			AddShape(ELBShapeKind::Trim, Road, At, Yaw, FVector(0.07, 0.07, 2.6), Z, TEXT("Metal"));
			AddShape(ELBShapeKind::Trim, Road, At, Yaw, FVector(0.03, 0.65, 0.7), Z + 1.9, Text == TEXT("SignStop") ? FName(TEXT("ContainerRed")) : FName(TEXT("PaintWhite")));
		}
		else if (Text == TEXT("BusStop"))
		{
			AddShape(ELBShapeKind::Trim, Road, At - Fwd * 0.7, Yaw, FVector(0.1, 4.0, 2.5), Z, TEXT("Metal"));
			AddShape(ELBShapeKind::Trim, Road, At, Yaw, FVector(1.75, 4.1, 0.1), Z + 2.5, TEXT("Metal"));
		}
		// 소화전 · 쓰레기통은 작아서 없으면 빼도 된다
	};
	// 남의 길 · 남이 깐 인도는 막힌 곳이 아니다(교차로 모서리) — 막는 것(건물 · 벽 · 엄폐 · 본진 둘레)만 본다
	auto PointFree = [&](const FVector2D& P, double Margin)
	{
		for (int32 BoxIndex : Near(P, Margin + 2.0))
		{
			const FBox2& Box = Boxes[BoxIndex];
			if (Box.Kind == FBox2::Solid && Box.Contains(P, Margin))
			{
				return false;
			}
		}
		return true;
	};

	// 높은 등급 · 넓은 길부터 — 모서리 인도는 앞 차례 길이 깔고, 뒤 차례 길의 인도는 그 바깥 선에서 멈춘다(두 판이 겹쳐 윗면이 깜빡이지 않게).
	TArray<int32> Order;
	for (int32 R = 0; R < Roads.Num(); ++R)
	{
		if (Roads[R].Class != EClass::None)
		{
			Order.Add(R);
		}
	}
	Order.Sort([&Roads](int32 L, int32 R)
	{
		if (Roads[L].Class != Roads[R].Class) { return Roads[L].Class > Roads[R].Class; }
		if (!FMath::IsNearlyEqual(Roads[L].HalfWid, Roads[R].HalfWid, 0.01)) { return Roads[L].HalfWid > Roads[R].HalfWid; }
		return L < R;
	});

	constexpr double CurbHeight = 0.15;
	for (int32 R : Order)
	{
		FRoad& Road = Roads[R];
		const double W = Road.HalfWid, L = Road.HalfLen, SW = Road.Rule.Sidewalk;
		const double Yaw = Road.YawAlong();
		const double WalkTop = Road.Top + CurbHeight;

		// ---- 인도 + 연석
		if (SW > 0.0)
		{
			for (int32 Side = 0; Side < 2; ++Side)
			{
				const double S = Side == 0 ? -1.0 : 1.0;
				const double V0 = S > 0.0 ? W : -(W + SW);
				const double V1 = S > 0.0 ? W + SW : -W;
				TArray<FVector2D> Cuts;
				for (int32 BoxIndex : Near(Road.C, L + W + SW + 1.0))
				{
					const FBox2& Box = Boxes[BoxIndex];
					if ((Box.Kind == FBox2::Road && Box.RoadIndex == R) || Box.RoadIndex == -2)
					{
						continue;
					}
					double U0, U1;
					if (BandRange(Road, Box, V0, V1, U0, U1))
					{
						Cuts.Add(FVector2D(U0, U1));
					}
				}
				Road.Walk[Side] = Subtract(-L, L, Cuts, 1.5);
				for (const FVector2D& Seg : Road.Walk[Side])
				{
					const double Mid = (Seg.X + Seg.Y) * 0.5, Len = Seg.Y - Seg.X;
					AddShape(ELBShapeKind::Platform, Road, Road.At(Mid, S * (W + SW * 0.5)), Yaw, FVector(Len, SW, WalkTop - Road.Z), Road.Z, TEXT("Concrete"));
					// 연석 — 인도 가장자리 20cm 밝은 돌(1cm 위로). 같은 회색 판 둘이 맞닿으면 위에서 단이 안 읽혔다
					// 길 쪽으로 1cm 내밀어 인도 옆면과 한 면에 겹치지 않게(깜빡임)
					AddShape(ELBShapeKind::Trim, Road, Road.At(Mid, S * (W + 0.1)), Yaw, FVector(Len, 0.22, WalkTop - Road.Z + 0.01), Road.Z, TEXT("Curb"));
					WalkMeters += Len;
					// 뒤 차례 길이 이 인도를 막는 것으로 본다
					FBox2 WalkBox;
					WalkBox.C = Road.At(Mid, S * (W + SW * 0.5));
					WalkBox.Ax = Road.U;
					WalkBox.Ay = Road.V;
					WalkBox.Hx = Len * 0.5;
					WalkBox.Hy = SW * 0.5;
					WalkBox.Kind = FBox2::Walk;
					WalkBox.RoadIndex = R;
					AddToCells(WalkBox, Boxes.Add(WalkBox));
				}
			}
		}

		// ---- 칠: 횡단보도 · 정지선 · 가운데 선
		const double PaintZ = Road.Top;
		const FVector PaintThick(0.0, 0.0, 0.012);
		TArray<FVector2D> Zones; // 가운데 선을 끊을 곳(교차로 + 횡단보도)
		if (Road.Rule.bPaint)
		{
			for (const FCrossing& X : Road.Crossings)
			{
				Zones.Add(FVector2D(X.A - 5.0, X.B + 5.0));
				// 팔(교차로 바깥으로 이어지는 쪽)마다 — 끝까지 3m가 안 남으면 그쪽엔 팔이 없다
				for (int32 Arm = 0; Arm < 2; ++Arm)
				{
					const double Dir = Arm == 0 ? -1.0 : 1.0;
					const double Edge = Arm == 0 ? X.A : X.B;
					if ((Arm == 0 && Edge < -L + 6.0) || (Arm == 1 && Edge > L - 6.0))
					{
						continue;
					}
					// 횡단보도 — 3m 띠, 그 길의 인도 선을 잇는다(띠 가운데가 교차로 가장자리에서 1.8m)
					const double Uc = Edge + Dir * 1.8;
					for (double VV = -W + 0.65; VV <= W - 0.4; VV += 1.0)
					{
						AddShape(ELBShapeKind::Trim, Road, Road.At(Uc, VV), Yaw, FVector(3.0, 0.5, 0.0) + PaintThick, PaintZ, TEXT("PaintWhite"));
					}
					// 정지선 — 들어오는 차로(오른쪽 통행: 이 팔에서 교차로로 오는 차는 −Dir 방향 → 그 오른쪽 = −Dir × V)만, 횡단보도 1m 앞
					const double StopU = Edge + Dir * 4.1;
					const double LaneV = -Dir * (W * 0.5);
					AddShape(ELBShapeKind::Trim, Road, Road.At(StopU, LaneV), Yaw, FVector(0.4, W - 0.4, 0.0) + PaintThick, PaintZ, TEXT("PaintWhite"));
				}
			}
			// 가운데 선 — 큰길은 노란 두 줄(넘지 말 것), 이면도로는 흰 점선(9m마다 3m)
			const TArray<FVector2D> Runs = Subtract(-L + 1.0, L - 1.0, Zones, 2.0);
			for (const FVector2D& Run : Runs)
			{
				if (Road.Class == EClass::Main)
				{
					for (double Off : { -0.12, 0.12 })
					{
						AddShape(ELBShapeKind::Trim, Road, Road.At((Run.X + Run.Y) * 0.5, Off), Yaw, FVector(Run.Y - Run.X, 0.12, 0.0) + PaintThick, PaintZ, TEXT("PaintYellow"));
					}
				}
				else
				{
					for (int32 K = FMath::CeilToInt(Run.X / 9.0); K * 9.0 + 1.5 <= Run.Y; ++K)
					{
						if (K * 9.0 - 1.5 < Run.X)
						{
							continue;
						}
						AddShape(ELBShapeKind::Trim, Road, Road.At(K * 9.0, 0.0), Yaw, FVector(3.0, 0.14, 0.0) + PaintThick, PaintZ, TEXT("PaintWhite"));
					}
				}
			}
		}

		// ---- 교차로 신호등 · 멈춤 표지 — 길 둘의 짝은 한 번만(앞 번호 길이)
		for (const FCrossing& X : Road.Crossings)
		{
			const FRoad& Other = Roads[X.Other];
			const bool bSignals = Road.Rule.bLights && Other.Rule.bLights && Road.Class >= EClass::Local && Other.Class >= EClass::Local;
			if (bSignals && R < X.Other)
			{
				// 내 팔(u 쪽)과 그 길 팔(내 V 쪽)이 둘 다 있는 모서리에만 — T자면 둘, 十자면 넷
				const bool bMyArm[2] = { X.A > -L + 3.0, X.B < L - 3.0 };
				bool bOtherArm[2] = { false, false };
				for (const FCrossing& Back : Other.Crossings)
				{
					if (Back.Other != R)
					{
						continue;
					}
					// 그 길의 팔 −U(o) · +U(o)가 내 V의 어느 쪽인가
					const double Sign = FVector2D::DotProduct(Other.U, Road.V) >= 0.0 ? 1.0 : -1.0;
					const bool bNeg = Back.A > -Other.HalfLen + 3.0, bPos = Back.B < Other.HalfLen - 3.0;
					bOtherArm[Sign > 0.0 ? 0 : 1] |= bNeg;
					bOtherArm[Sign > 0.0 ? 1 : 0] |= bPos;
				}
				for (int32 SU = 0; SU < 2; ++SU)
				{
					for (int32 SV = 0; SV < 2; ++SV)
					{
						if (!bMyArm[SU] || !bOtherArm[SV])
						{
							continue;
						}
						const double DU = SU == 0 ? -1.0 : 1.0, DV = SV == 0 ? -1.0 : 1.0;
						const double UU = SU == 0 ? X.A - 0.9 : X.B + 0.9;
						const FVector2D P = Road.At(UU, DV * (W + 0.8));
						if (!PointFree(P, 0.3))
						{
							continue;
						}
						// 모서리마다 팔을 번갈아 — 둘은 내 길 위로, 둘은 그 길 위로(어느 쪽 차든 신호를 본다)
						const FVector2D Arm = DU * DV < 0.0 ? -Road.V * DV : -Road.U * DU;
						AddProp(TEXT("TrafficLight"), Road, P, FMath::RadiansToDegrees(FMath::Atan2(Arm.Y, Arm.X)), WalkTop);
					}
				}
			}
			else if (!bSignals && Other.Class > Road.Class)
			{
				// 작은 길이 큰길에 닿는 곳 — 들어오는 차의 오른쪽에 멈춤 표지
				for (int32 Arm = 0; Arm < 2; ++Arm)
				{
					const double Dir = Arm == 0 ? -1.0 : 1.0;
					const double Edge = Arm == 0 ? X.A : X.B;
					if ((Arm == 0 && Edge < -L + 4.0) || (Arm == 1 && Edge > L - 4.0))
					{
						continue;
					}
					const double UU = Edge + Dir * (Other.Rule.Sidewalk + 0.8);
					const double VV = -Dir * (W + (SW > 0.0 ? FMath::Min(SW - 0.3, 0.6) : 0.5));
					const FVector2D P = Road.At(UU, VV);
					if (PointFree(P, 0.3))
					{
						AddProp(TEXT("SignStop"), Road, P, Yaw, SW > 0.0 ? WalkTop : Road.Z);
					}
				}
			}
		}

		// ---- 인도 소품 — 가로등 · 속도 표지 · 정류장 · 소화전 · 쓰레기통
		TArray<FVector2D> Placed; // 이 길에 세운 것(겹치지 않게)
		auto Clear = [&Placed](const FVector2D& P, double Gap)
		{
			for (const FVector2D& Q : Placed)
			{
				if (FVector2D::DistSquared(P, Q) < Gap * Gap)
				{
					return false;
				}
			}
			return true;
		};
		TArray<FVector2D> BusZones[2];
		if (SW > 0.0)
		{
			// 가로등 — 큰길은 양쪽, 이면도로는 엇갈려. 칸은 길 가운데에서 대칭(거울 짝 길이 같은 자리에 선다)
			if (Road.Rule.LampEvery > 0.0)
			{
				const double S = Road.Rule.LampEvery;
				for (int32 K = -FMath::FloorToInt(L / S); K <= FMath::FloorToInt(L / S); ++K)
				{
					const double UU = K * S;
					if (FMath::Abs(UU) > L - 2.0 || Road.NearCrossing(UU, 7.0))
					{
						continue;
					}
					for (int32 Side = 0; Side < 2; ++Side)
					{
						if (Road.Class != EClass::Main && ((K % 2 + 2) % 2) != Side)
						{
							continue;
						}
						const double DS = Side == 0 ? -1.0 : 1.0;
						const FVector2D P = Road.At(UU, DS * (W + 0.45));
						if (Road.OnWalk(Side, UU - 0.4, UU + 0.4) && PointFree(P, 0.3))
						{
							const FVector2D Arm = -Road.V * DS;
							AddProp(TEXT("StreetLamp"), Road, P, FMath::RadiansToDegrees(FMath::Atan2(Arm.Y, Arm.X)), WalkTop);
							Placed.Add(P);
						}
					}
				}
			}
			// 버스 정류장 — 큰길, 70m 칸마다 반, 인도가 6m 넘게 이어진 곳. 140m 칸이었을 때 칸 자리가 교차로(±18m)에 걸리면 250m 길에 하나도 안 섰다
			if (Road.Class == EClass::Main && SW >= 2.5)
			{
				for (int32 K = -FMath::FloorToInt(L / 70.0) - 1; K <= FMath::FloorToInt(L / 70.0); ++K)
				{
					const double UU = (K + 0.5) * 70.0;
					if (FMath::Abs(UU) > L - 8.0 || Road.NearCrossing(UU, 18.0))
					{
						continue;
					}
					// 옆은 두 후보 자리의 씨앗을 견줘 고른다 — 거울 짝 길에서 옆이 뒤집혀도 같은 자리가 이긴다
					const int32 Side = Chance(Road.At(UU, W + SW - 0.85), Mirror, 31) > Chance(Road.At(UU, -(W + SW - 0.85)), Mirror, 31) ? 1 : 0;
					const double DS = Side == 0 ? -1.0 : 1.0;
					const FVector2D P = Road.At(UU, DS * (W + SW - 0.85));
					if (Chance(P, Mirror, 37) > 0.5 || !Road.OnWalk(Side, UU - 3.0, UU + 3.0) || !PointFree(P, 1.0) || !Clear(P, 3.0))
					{
						continue;
					}
					const FVector2D Face = -Road.V * DS;
					AddProp(TEXT("BusStop"), Road, P, FMath::RadiansToDegrees(FMath::Atan2(Face.Y, Face.X)), WalkTop);
					Placed.Add(P);
					BusZones[Side].Add(FVector2D(UU - 12.0, UU + 9.0));
					const FVector2D Bin = Road.At(UU + 2.7, DS * (W + SW - 0.4));
					if (Road.OnWalk(Side, UU + 2.3, UU + 3.1))
					{
						AddProp(TEXT("TrashBin"), Road, Bin, Yaw, WalkTop);
						Placed.Add(Bin);
					}
				}
			}
			// 속도 표지 — 큰길 120m 칸마다
			if (Road.Class == EClass::Main)
			{
				for (int32 K = -FMath::FloorToInt(L / 120.0) - 1; K <= FMath::FloorToInt(L / 120.0); ++K)
				{
					const double UU = (K + 0.5) * 120.0 + 20.0;
					if (FMath::Abs(UU) > L - 4.0 || Road.NearCrossing(UU, 12.0))
					{
						continue;
					}
					const int32 Side = Chance(Road.At(UU, W + SW - 0.35), Mirror, 41) > Chance(Road.At(UU, -(W + SW - 0.35)), Mirror, 41) ? 1 : 0;
					const double DS = Side == 0 ? -1.0 : 1.0;
					const FVector2D P = Road.At(UU, DS * (W + SW - 0.35));
					if (Road.OnWalk(Side, UU - 0.3, UU + 0.3) && PointFree(P, 0.3) && Clear(P, 2.0))
					{
						AddProp(TEXT("SignSpeed"), Road, P, Yaw, WalkTop);
						Placed.Add(P);
					}
				}
			}
			// 소화전(연석 쪽) · 쓰레기통(건물 쪽) — 드문드문
			for (int32 K = -FMath::FloorToInt(L / 24.0) - 1; K <= FMath::FloorToInt(L / 24.0); ++K)
			{
				const double UU = (K + 0.5) * 24.0;
				// 교차로 6m 안은 비운다 — 3m였을 때 소화전이 횡단보도 끝 연석에 서서 건너는 길을 막았다(StreetTest 사진)
				if (FMath::Abs(UU) > L - 2.0 || Road.NearCrossing(UU, 6.0))
				{
					continue;
				}
				for (int32 Side = 0; Side < 2; ++Side)
				{
					const double DS = Side == 0 ? -1.0 : 1.0;
					const bool bHydrant = ((K % 2 + 2) % 2) == 0;
					const FVector2D P = Road.At(UU, DS * (bHydrant ? W + 0.35 : W + SW - 0.35));
					if (Chance(P, Mirror, bHydrant ? 53 : 59) > (bHydrant ? 0.3 : 0.35))
					{
						continue;
					}
					if (Road.OnWalk(Side, UU - 0.4, UU + 0.4) && PointFree(P, 0.3) && Clear(P, 1.5))
					{
						AddProp(bHydrant ? FName(TEXT("Hydrant")) : FName(TEXT("TrashBin")), Road, P, Yaw, WalkTop);
						Placed.Add(P);
					}
				}
			}
		}

		// ---- 세워 둔 차 — 길가 차로, 6.5m 칸(길 가운데에서 대칭), 교차로 · 횡단보도 · 정류장 앞은 비움
		if (Road.Rule.Parking > 0.0 && W >= 3.0)
		{
			static const FName Cars[] = { TEXT("ParkedCarGrey"), TEXT("ParkedCarWhite"), TEXT("ParkedCarRed"), TEXT("ParkedCarBlue"), TEXT("ParkedCarGrey") };
			for (int32 K = -FMath::FloorToInt(L / 6.5); K <= FMath::FloorToInt(L / 6.5); ++K)
			{
				const double UU = K * 6.5;
				if (FMath::Abs(UU) > L - 4.0 || Road.NearCrossing(UU, 14.0))
				{
					continue;
				}
				for (int32 Side = 0; Side < 2; ++Side)
				{
					const double DS = Side == 0 ? -1.0 : 1.0;
					bool bBus = false;
					for (const FVector2D& Zone : BusZones[Side])
					{
						bBus |= UU > Zone.X && UU < Zone.Y;
					}
					const FVector2D P = Road.At(UU, DS * (W - 1.15));
					const double Pick = Chance(P, Mirror, 67);
					if (bBus || Pick > Road.Rule.Parking || !PointFree(P, 2.5))
					{
						continue;
					}
					// 오른쪽 통행 — +V 쪽 차는 +U를 본다. 조금씩 비뚤게(가지런하면 주차장 그림이다)
					const double Jitter = (Chance(P, Mirror, 71) - 0.5) * 4.0;
					const double CarYaw = Yaw + (DS > 0.0 ? 0.0 : 180.0) + Jitter;
					const FName Car = Cars[FMath::Min(4, FMath::FloorToInt(Chance(P, Mirror, 73) * 5.0))];
					AddProp(Car, Road, P + Road.U * ((Chance(P, Mirror, 79) - 0.5) * 0.8), CarYaw, Road.Top);
				}
			}
		}
	}

	FString Summary;
	for (const TPair<FName, int32>& Pair : Counts)
	{
		Summary += FString::Printf(TEXT(" · %s %d"), *Pair.Key.ToString(), Pair.Value);
	}
	UE_LOG(LogLBStreets, Log, TEXT("%s 거리: 길 %d개 · 인도 %.0fm · 모양 %d개%s"), *Spec.Name, Streets, WalkMeters, Out.Num(), *Summary);
	Spec.Shapes.Append(MoveTemp(Out));
}
}
