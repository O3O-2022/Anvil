// Forge · LevelBuilder — 건물 겉모습(대기열 91). 무엇을 왜 이렇게 세우나는 `LevelBuilderExterior.h` 머리.
//
// **충돌과 보이는 것을 가른다.** 경사 지붕 · 처마 · 차양 · 발코니 · 간판은 전부 `Trim`(부딪히지 않음 · 내비 · 검사가 안 봄)이고, 싸움의 모양은
// 예전 그대로 벽 · 평지붕 판이 정한다. 경사판을 충돌로 두면 내비메시가 지붕 위에 깔리고(경사 44° 밑은 걸을 수 있다) 문 자리 · 엄폐 셈이 전부
// "Yaw만 도는 상자"를 가정하는 검사(`LB.Check`)와 어긋난다. 담 · 위층 껍데기 · 계단실 탑 · 캐노피 기둥 · 주유기처럼 사람이 부딪히고 숨는 것만 충돌.
//
// 메쉬를 새로 안 만든다 — 상자 하나(설정 `BlockMesh`)를 늘리고 기울여 인스턴스로 그린다. 재질마다 층 하나라 새 종류를 많이 세워도 그리기
// 호출은 재질 수만큼만 는다(박공 지붕 집 백 채 = 지붕 재질 한 층). 삼각 박공 벽 · 모임 지붕의 사다리꼴은 상자를 25 ~ 35cm 띠로 층층이 쌓는다.

#include "LevelBuilderExterior.h"
#include "LevelBuilderSettings.h"

namespace LBExterior
{
	namespace
	{
		/**
		 * 유리 판 — 설정 이름표의 `WindowGlass`(짙은 매끈 반사 판). 예전엔 이름표에 유리가 없어 컨테이너 철판(`ContainerBlue`)을 빌렸는데, 골판 무늬가
		 * 세로 줄로 보여 가게 유리가 블라인드 내린 창 같았다(사용자 12-05). 이름이 없거나 재질이 없는 기계는 예전 철판으로
		 */
		FName GlassMaterial()
		{
			static const FName Glass(TEXT("WindowGlass"));
			static const FName Fallback(TEXT("ContainerBlue"));
			const ULevelBuilderSettings* Settings = GetDefault<ULevelBuilderSettings>();
			return Settings && Settings->FindMaterial(Glass) ? Glass : Fallback;
		}
		/** 옥상 물탱크 통 — 푸른 철통(유리가 아니다) */
		const FName TankMaterial(TEXT("ContainerBlue"));
		const FName NeonMaterial(TEXT("Neon1"));

		/** 줄마다 다른 색(차양 · 간판) — 한 거리의 가게가 다 같은 색이면 복사한 것으로 보인다. */
		FName AccentColor(int32 Seed)
		{
			static const FName Colors[3] = { TEXT("ContainerRed"), TEXT("ContainerBlue"), TEXT("ContainerOlive") };
			return Colors[FMath::Abs(Seed) % 3];
		}

		struct FEmitter
		{
			const FLBShape& Root;
			TArray<FLBShape>& Out;
			FRotator Rot;

			FEmitter(const FLBShape& InRoot, TArray<FLBShape>& InOut) : Root(InRoot), Out(InOut), Rot(0.0, InRoot.Yaw, 0.0) {}

			FLBShape Base(ELBShapeKind Kind, double X, double Y) const
			{
				FLBShape Piece = Root;
				Piece.Kind = Kind;
				Piece.ActorKind = NAME_None;
				Piece.Name.Reset();
				Piece.Props.Reset();
				Piece.Dig = 0.0;
				Piece.bGround = false;
				Piece.bInvisible = false;
				Piece.Pitch = 0.0;
				Piece.Roll = 0.0;
				const FVector World = Rot.RotateVector(FVector(X, Y, 0.0));
				Piece.Center = Root.Center + FVector2D(World.X, World.Y);
				Piece.Yaw = Root.Yaw;
				Piece.bHasYaw = true;
				return Piece;
			}

			/** 가운데(건물 기준 x, y, z)와 크기 · 기울기로. */
			void Box(ELBShapeKind Kind, const FVector& C, const FVector& S, FName Material, double LocalYaw = 0.0, double Pitch = 0.0, double Roll = 0.0)
			{
				if (S.X < 0.02 || S.Y < 0.02 || S.Z < 0.02)
				{
					return;
				}
				FLBShape Piece = Base(Kind, C.X, C.Y);
				Piece.Size = S;
				Piece.Z = Root.Z + C.Z - S.Z * 0.5;
				Piece.Yaw = Root.Yaw + LocalYaw;
				Piece.Pitch = Pitch;
				Piece.Roll = Roll;
				Piece.Material = Material;
				Out.Add(Piece);
			}

			/** 밑면 높이로(기울지 않은 상자). */
			void Up(ELBShapeKind Kind, double X, double Y, double Z0, double SX, double SY, double SZ, FName Material)
			{
				Box(Kind, FVector(X, Y, Z0 + SZ * 0.5), FVector(SX, SY, SZ), Material);
			}

			void Prop(FName Name, double X, double Y, double Z, double LocalYaw, double Scale)
			{
				FLBShape Piece = Base(ELBShapeKind::Prop, X, Y);
				Piece.ActorKind = Name;
				Piece.Material = NAME_None;
				Piece.Size = FVector(Scale);
				Piece.Z = Root.Z + Z;
				Piece.Yaw = FRotator::NormalizeAxis(Root.Yaw + LocalYaw);
				Out.Add(Piece);
			}

			void Clear(FName What, double X, double Y, double Z0, double SX, double SY, double SZ)
			{
				FLBShape Piece = Base(ELBShapeKind::Clear, X, Y);
				Piece.ActorKind = What;
				Piece.Material = NAME_None;
				Piece.Size = FVector(SX, SY, SZ);
				Piece.Z = Root.Z + Z0;
				Out.Add(Piece);
			}
		};

		/**
		 * **지붕 틀** — 용마루가 긴 변을 따른다(u = 용마루 방향, v = 경사 방향). 세로가 더 길면 90° 돌려 같은 셈을 쓴다 — 짧은 변에 용마루를 두면
		 * 지붕이 탑처럼 솟는다(14×10 집에 33°면 4.5m 대신 3.2m).
		 */
		struct FRoof
		{
			FEmitter& E;
			bool bSwap = false;
			double Lu = 0.0;
			double Dv = 0.0;
			/** 지붕판이 얹히는 높이(벽 윗면 바깥 모서리). */
			double ZTop = 0.0;

			void Piece(const FVector& C, const FVector& S, FName Material, double Yaw = 0.0, double Pitch = 0.0, double Roll = 0.0)
			{
				const FVector Local = bSwap ? FVector(-C.Y, C.X, C.Z) : C;
				E.Box(ELBShapeKind::Trim, Local, S, Material, (bSwap ? 90.0 : 0.0) + Yaw, Pitch, Roll);
			}
		};

		/** 박공 벽 · 아치 벽 — 벽 면 안에 띠를 층층이(폭은 띠 윗변에서 재어 지붕선 밖으로 안 나간다). */
		void EndFill(FRoof& R, double WallThick, FName Material, double Rise, TFunctionRef<double(double)> WidthAt)
		{
			const int32 Bands = FMath::Clamp(FMath::CeilToInt(Rise / 0.28), 2, 40);
			const double Band = Rise / Bands;
			for (const double Sign : { 1.0, -1.0 })
			{
				const double U = Sign * (R.Lu * 0.5 - WallThick * 0.5);
				for (int32 I = 0; I < Bands; ++I)
				{
					// 첫 띠는 처마 돌림띠(0.35m) 밑까지 내려 벽과 박공 사이 틈이 안 보이게
					const double Z0 = R.ZTop + I * Band - (I == 0 ? 0.4 : 0.0);
					const double Z1 = R.ZTop + (I + 1) * Band;
					const double Width = WidthAt((I + 1) * Band);
					if (Width < 0.08)
					{
						break;
					}
					R.Piece(FVector(U, 0.0, (Z0 + Z1) * 0.5), FVector(WallThick * 0.9, Width, Z1 - Z0), Material);
				}
			}
		}

		void Gable(FRoof& R, const FFrame& F, double PitchDeg, double Eave, FName Material, bool bChimney)
		{
			const double A = FMath::DegreesToRadians(FMath::Clamp(PitchDeg, 8.0, 60.0));
			const double TanA = FMath::Tan(A), CosA = FMath::Cos(A), SinA = FMath::Sin(A);
			const double T = 0.16;
			const double Half = R.Dv * 0.5;
			const double Rise = Half * TanA;
			const double Run = Half + Eave;
			// 용마루 너머로 12cm 겹친다 — 맞닿게만 두면 두 판 사이로 하늘이 실처럼 보였다(기운 상자 모서리끼리는 정확히 안 맞는다)
			const double Overlap = 0.12;
			const double SlopeLen = Run / CosA + Overlap;
			for (const double Sign : { 1.0, -1.0 })
			{
				const double VMid = Sign * (Run - Overlap * CosA) * 0.5;
				const double ZPlane = R.ZTop + Rise - FMath::Abs(VMid) * TanA;
				R.Piece(FVector(0.0, VMid + Sign * SinA * T * 0.5, ZPlane + CosA * T * 0.5), FVector(R.Lu + 2.0 * Eave, SlopeLen, T), Material, 0.0, 0.0, Sign * FMath::RadiansToDegrees(A));
			}
			// 용마루 덮개
			R.Piece(FVector(0.0, 0.0, R.ZTop + Rise + T / CosA + 0.03), FVector(R.Lu + 2.0 * Eave + 0.1, 0.36, 0.14), F.LedgeMaterial);
			// 박공 벽(벽 재질) + 환기창(어두운 판)
			EndFill(R, F.Wall, F.WallMaterial, Rise, [&](double Above) { return R.Dv - 2.0 * Above / TanA; });
			/**
			 * **박공 띠**(벽 면, 지붕선 바로 밑) — 층층이 쌓은 박공 벽의 톱니가 처마 밑으로 계단처럼 보였다(2026-12-04 첫 사진). 경사를 따라 기운 띠
			 * (높이 0.5m ≥ 띠 한 칸 0.28m의 수직 길이)가 톱니를 덮는다.
			 */
			{
				const double Board = 0.5;
				const double Len = Half / CosA + 0.1;
				for (const double SU : { 1.0, -1.0 })
				{
					const double U = SU * (R.Lu * 0.5 - F.Wall * 0.5);
					for (const double SV : { 1.0, -1.0 })
					{
						// 판 윗변이 지붕선(벽 면에서 z = ZTop + Rise − |v|·tanA)에 붙게 — 가운데를 법선 반대로 Board/2
						const double V = SV * Half * 0.5;
						const double ZLine = R.ZTop + Rise - Half * 0.5 * TanA;
						R.Piece(FVector(U, V - SV * SinA * Board * 0.5, ZLine - CosA * Board * 0.5), FVector(F.Wall + 0.06, Len, Board), F.LedgeMaterial, 0.0, 0.0, SV * FMath::RadiansToDegrees(A));
					}
				}
			}
			if (Rise > 1.4)
			{
				for (const double Sign : { 1.0, -1.0 })
				{
					R.Piece(FVector(Sign * (R.Lu * 0.5 - F.Wall * 0.45), 0.0, R.ZTop + Rise * 0.42), FVector(F.Wall + 0.04, 0.8, 0.5), GlassMaterial());
				}
			}
			if (bChimney)
			{
				// 용마루에서 조금 떨어진 한쪽 경사 — 굴뚝은 지붕을 뚫고 용마루보다 높이 솟는다(불이 붙지 않게, 실물 규칙 0.6m)
				const double U = R.Lu * 0.27;
				const double V = Half * 0.4;
				const double Top = R.ZTop + Rise + 0.7;
				R.Piece(FVector(U, V, (R.ZTop + Top) * 0.5), FVector(0.75, 0.75, Top - R.ZTop), TEXT("Brick"));
				R.Piece(FVector(U, V, Top + 0.05), FVector(0.92, 0.92, 0.1), TEXT("Rock"));
			}
		}

		/**
		 * **모임 지붕** — 네 면이 같은 경사. 긴 면은 사다리꼴, 짧은 면은 세모라 상자 한 장으로 안 된다: 경사를 따라 띠로 자르고 띠마다 길이를 줄인다.
		 * 띠 길이는 안쪽 끝에서 재어(짧게) 추녀마루 밖으로 안 나가게 하고, 생기는 톱니는 추녀마루 덮개(네 줄)가 덮는다.
		 */
		void Hip(FRoof& R, const FFrame& F, double PitchDeg, double Eave, FName Material)
		{
			const double A = FMath::DegreesToRadians(FMath::Clamp(PitchDeg, 8.0, 50.0));
			const double TanA = FMath::Tan(A), CosA = FMath::Cos(A), SinA = FMath::Sin(A);
			const double Deg = FMath::RadiansToDegrees(A);
			const double T = 0.16;
			const double Run = R.Dv * 0.5 + Eave;
			const double Rise = R.Dv * 0.5 * TanA;
			const double LongLen = R.Lu + 2.0 * Eave;
			const double ShortLen = R.Dv + 2.0 * Eave;
			const int32 Bands = FMath::Clamp(FMath::CeilToInt(Run / 0.32), 3, 40);
			const double Band = Run / Bands;
			auto PlaneZ = [&](double Inward) { return R.ZTop - Eave * TanA + Inward * TanA; };
			for (int32 J = 0; J < Bands; ++J)
			{
				const double D0 = J * Band, D1 = (J + 1) * Band;
				const double Mid = (D0 + D1) * 0.5;
				const double Len = Band / CosA + 0.03;
				const double Z = PlaneZ(Mid) + CosA * T * 0.5;
				for (const double Sign : { 1.0, -1.0 })
				{
					// 긴 면(경사가 v 쪽)
					const double Along = LongLen - 2.0 * D1 + 0.04;
					if (Along > 0.05)
					{
						R.Piece(FVector(0.0, Sign * (Run - Mid) + Sign * SinA * T * 0.5, Z), FVector(Along, Len, T), Material, 0.0, 0.0, Sign * Deg);
					}
					// 짧은 면(경사가 u 쪽) — +u 끝은 +X가 내려가야 하므로 Pitch가 음수
					const double Across = ShortLen - 2.0 * D1 + 0.04;
					if (Across > 0.05)
					{
						const double UEdge = R.Lu * 0.5 + Eave;
						R.Piece(FVector(Sign * (UEdge - Mid) + Sign * SinA * T * 0.5, 0.0, Z), FVector(Len, Across, T), Material, 0.0, -Sign * Deg, 0.0);
					}
				}
			}
			// 추녀마루 넷 + 용마루 — 처마 귀퉁이에서 용마루 끝까지
			const double RidgeHalf = FMath::Max(0.0, R.Lu * 0.5 - R.Dv * 0.5);
			const FVector RidgeEnd(RidgeHalf, 0.0, R.ZTop + Rise);
			const double CapZ = T / CosA + 0.04;
			for (const double SU : { 1.0, -1.0 })
			{
				for (const double SV : { 1.0, -1.0 })
				{
					const FVector From(SU * (R.Lu * 0.5 + Eave), SV * Run, PlaneZ(0.0));
					const FVector To(SU * RidgeEnd.X, 0.0, RidgeEnd.Z);
					const FVector Delta = To - From;
					const double Horizontal = FVector2D(Delta.X, Delta.Y).Size();
					const double Yaw = FMath::RadiansToDegrees(FMath::Atan2(Delta.Y, Delta.X));
					const double Pitch = FMath::RadiansToDegrees(FMath::Atan2(Delta.Z, Horizontal));
					R.Piece((From + To) * 0.5 + FVector(0.0, 0.0, CapZ), FVector(Delta.Size() + 0.1, 0.42, 0.12), F.LedgeMaterial, Yaw, Pitch, 0.0);
				}
			}
			if (RidgeHalf > 0.05)
			{
				R.Piece(FVector(0.0, 0.0, R.ZTop + Rise + CapZ), FVector(RidgeHalf * 2.0 + 0.2, 0.42, 0.12), F.LedgeMaterial);
			}
		}

		/** **아치 지붕**(퀀셋 · 격납고) — 벽 위에 낮은 원호(높이 = 폭의 0.38). 원호를 14토막 판으로, 양 끝 벽은 반달 띠로 채운다. */
		void Arch(FRoof& R, const FFrame& F, FName Material)
		{
			const double Half = R.Dv * 0.5;
			const double RiseH = R.Dv * 0.38;
			const double Radius = (Half * Half + RiseH * RiseH) / (2.0 * RiseH);
			const double CenterZ = R.ZTop + RiseH - Radius;
			// 처마만큼 원호를 벽 밖으로 조금 더 — 벽 윗모서리가 드러나지 않게
			const double Phi = FMath::Asin(FMath::Min(1.0, (Half + 0.25) / Radius));
			const int32 Segments = 14;
			const double T = 0.14;
			for (int32 I = 0; I < Segments; ++I)
			{
				const double Th0 = -Phi + 2.0 * Phi * I / Segments;
				const double Th1 = -Phi + 2.0 * Phi * (I + 1) / Segments;
				const double ThM = (Th0 + Th1) * 0.5;
				const double Chord = 2.0 * Radius * FMath::Sin((Th1 - Th0) * 0.5) + 0.06;
				const double Rad = Radius * FMath::Cos((Th1 - Th0) * 0.5) + T * 0.5;
				R.Piece(FVector(0.0, Rad * FMath::Sin(ThM), CenterZ + Rad * FMath::Cos(ThM)), FVector(R.Lu + 0.3, Chord, T), Material, 0.0, 0.0, FMath::RadiansToDegrees(ThM));
			}
			// 갈비(골조) 넷 — 매끈한 원통이면 장난감 같았다
			for (int32 Rib = 1; Rib <= 4; ++Rib)
			{
				const double U = -R.Lu * 0.5 + R.Lu * Rib / 5.0;
				for (int32 I = 0; I < Segments; ++I)
				{
					const double ThM = -Phi + 2.0 * Phi * (I + 0.5) / Segments;
					const double Rad = Radius + T + 0.04;
					R.Piece(FVector(U, Rad * FMath::Sin(ThM), CenterZ + Rad * FMath::Cos(ThM)), FVector(0.14, 2.0 * Radius * FMath::Sin(Phi / Segments) + 0.05, 0.08), F.LedgeMaterial, 0.0, 0.0, FMath::RadiansToDegrees(ThM));
				}
			}
			EndFill(R, F.Wall, F.WallMaterial, RiseH, [&](double Above)
			{
				const double Dz = R.ZTop + Above - CenterZ;
				return 2.0 * FMath::Sqrt(FMath::Max(0.0, Radius * Radius - Dz * Dz));
			});
		}

		/** 평지붕 난간(부딪히지 않음 — 옥상에 오를 길이 없는 건물; 오를 수 있으면 펼치기가 이미 0.5m 충돌 난간을 세웠다) + 갓돌. */
		void Parapet(FEmitter& E, const FFrame& F, double ZTop, double Height)
		{
			const double W = F.W, D = F.D, T = 0.22;
			E.Up(ELBShapeKind::Trim, 0.0, -D * 0.5 + T * 0.5, ZTop, W, T, Height, F.WallMaterial);
			E.Up(ELBShapeKind::Trim, 0.0, D * 0.5 - T * 0.5, ZTop, W, T, Height, F.WallMaterial);
			E.Up(ELBShapeKind::Trim, -W * 0.5 + T * 0.5, 0.0, ZTop, T, D - 2.0 * T, Height, F.WallMaterial);
			E.Up(ELBShapeKind::Trim, W * 0.5 - T * 0.5, 0.0, ZTop, T, D - 2.0 * T, Height, F.WallMaterial);
			const double C = T + 0.1;
			E.Up(ELBShapeKind::Trim, 0.0, -D * 0.5 + T * 0.5, ZTop + Height, W + 0.1, C, 0.08, F.LedgeMaterial);
			E.Up(ELBShapeKind::Trim, 0.0, D * 0.5 - T * 0.5, ZTop + Height, W + 0.1, C, 0.08, F.LedgeMaterial);
			E.Up(ELBShapeKind::Trim, -W * 0.5 + T * 0.5, 0.0, ZTop + Height, C, D, 0.08, F.LedgeMaterial);
			E.Up(ELBShapeKind::Trim, W * 0.5 - T * 0.5, 0.0, ZTop + Height, C, D, 0.08, F.LedgeMaterial);
		}

		/** 옥상 물탱크(받침 + 통) — 한국 · 중동 옥상의 가장 흔한 실루엣. */
		void WaterTank(FEmitter& E, double X, double Y, double Z)
		{
			E.Up(ELBShapeKind::Trim, X, Y, Z, 2.2, 1.7, 0.45, TEXT("Metal"));
			E.Up(ELBShapeKind::Trim, X, Y, Z + 0.45, 2.0, 1.5, 1.4, TankMaterial);
			E.Up(ELBShapeKind::Trim, X, Y, Z + 1.85, 0.5, 0.5, 0.15, TEXT("Metal"));
		}

		/**
		 * **위층 껍데기** — 들어가는 층 위로 덩어리 하나(충돌 — 총알 · 시야를 막는다)에 층 띠 · 창 판. 15층 아파트를 실내까지 펼치면 층마다 벽 · 계단 ·
		 * 가구 · 등이 수백 개라(한 동에 등만 수십 개) 저사양 목표에 못 맞춘다. 사람이 들어가 싸우는 곳은 아래 몇 층이다.
		 */
		void Shell(FEmitter& E, const FFrame& F, const FStyle& S, const TArray<double>& CoreXs)
		{
			const double Z0 = F.Floors * F.H + 0.3;
			const double Z1 = (F.Floors + S.ShellFloors) * F.H;
			E.Up(ELBShapeKind::Block, 0.0, 0.0, Z0, F.W, F.D, Z1 - Z0, F.WallMaterial);
			const int32 NorthCount = FMath::Max(0, FMath::FloorToInt((F.W - 2.0) / 3.5));
			const int32 SideCount = FMath::Max(0, FMath::FloorToInt((F.D - 2.0) / 3.5));
			for (int32 Floor = F.Floors; Floor < F.Floors + S.ShellFloors; ++Floor)
			{
				const double ZF = Floor * F.H;
				// 층 띠(북 · 동 · 서) — 남쪽은 발코니가 층을 말한다
				E.Up(ELBShapeKind::Trim, 0.0, F.D * 0.5 + 0.03, ZF - 0.08, F.W + 0.1, 0.08, 0.16, F.LedgeMaterial);
				E.Up(ELBShapeKind::Trim, -F.W * 0.5 - 0.03, 0.0, ZF - 0.08, 0.08, F.D + 0.1, 0.16, F.LedgeMaterial);
				E.Up(ELBShapeKind::Trim, F.W * 0.5 + 0.03, 0.0, ZF - 0.08, 0.08, F.D + 0.1, 0.16, F.LedgeMaterial);
				for (int32 I = 0; I < NorthCount; ++I)
				{
					const double X = -F.W * 0.5 + (I + 1) * F.W / (NorthCount + 1);
					if (CoreXs.ContainsByPredicate([X](double Core) { return FMath::Abs(Core - X) < 2.4; }))
					{
						continue;
					}
					E.Up(ELBShapeKind::Trim, X, F.D * 0.5 + 0.02, ZF + 0.95, 1.2, 0.04, 1.15, GlassMaterial());
					E.Up(ELBShapeKind::Trim, X, F.D * 0.5 + 0.07, ZF + 0.88, 1.4, 0.14, 0.07, F.LedgeMaterial);
				}
				for (int32 I = 0; I < SideCount; ++I)
				{
					const double Y = -F.D * 0.5 + (I + 1) * F.D / (SideCount + 1);
					for (const double Sign : { 1.0, -1.0 })
					{
						E.Up(ELBShapeKind::Trim, Sign * (F.W * 0.5 + 0.02), Y, ZF + 0.95, 0.04, 1.0, 1.15, GlassMaterial());
					}
				}
				if (!S.bBalconies)
				{
					for (int32 I = 0; I < NorthCount; ++I)
					{
						const double X = -F.W * 0.5 + (I + 1) * F.W / (NorthCount + 1);
						E.Up(ELBShapeKind::Trim, X, -F.D * 0.5 - 0.02, ZF + 0.95, 1.2, 0.04, 1.15, GlassMaterial());
					}
				}
			}
		}

		/**
		 * **발코니 줄**(남쪽, 2층부터 꼭대기까지) — 층마다 바닥판 · 난간 · (껍데기 층은) 유리 샷시 한 장씩, 세대 칸막이는 위아래 한 장. 들어가는 층의
		 * 난간은 창 밑(0.85m)까지만, 유리는 없다 — 창을 가리는 장식은 밖에서 안이 안 보이는데 안에서는 쏠 수 있는 판이 된다(공정성).
		 */
		void Balconies(FEmitter& E, const FFrame& F, const FStyle& S)
		{
			const double Depth = 1.3;
			const int32 Total = F.Floors + S.ShellFloors;
			const double Front = -F.D * 0.5 - Depth;
			for (int32 Floor = 1; Floor < Total; ++Floor)
			{
				const double ZF = Floor * F.H;
				const bool bShellFloor = Floor >= F.Floors;
				E.Up(ELBShapeKind::Trim, 0.0, -F.D * 0.5 - Depth * 0.5, ZF - 0.16, F.W - 0.2, Depth, 0.16, F.LedgeMaterial);
				E.Up(ELBShapeKind::Trim, 0.0, Front + 0.06, ZF, F.W - 0.2, 0.12, bShellFloor ? 1.05 : 0.85, F.WallMaterial);
				if (bShellFloor)
				{
					E.Up(ELBShapeKind::Trim, 0.0, Front + 0.08, ZF + 1.05, F.W - 0.4, 0.04, F.H - 1.3, GlassMaterial());
					// 샷시 띠(창틀 가로대)
					E.Up(ELBShapeKind::Trim, 0.0, Front + 0.04, ZF + 1.05, F.W - 0.4, 0.06, 0.06, TEXT("Metal"));
				}
			}
			// 꼭대기 처마판
			E.Up(ELBShapeKind::Trim, 0.0, -F.D * 0.5 - Depth * 0.5, Total * F.H - 0.16, F.W - 0.2, Depth, 0.16, F.LedgeMaterial);
			const int32 Units = FMath::Max(1, FMath::RoundToInt(F.W / 8.5));
			for (int32 K = 0; K <= Units; ++K)
			{
				const double X = -F.W * 0.5 + 0.1 + K * (F.W - 0.2) / Units;
				E.Up(ELBShapeKind::Trim, X, -F.D * 0.5 - Depth * 0.5, F.H - 0.16, 0.22, Depth + 0.02, (Total - 1) * F.H + 0.16, F.WallMaterial);
			}
		}

		/** 가게 앞 — 차양(기운 판 + 앞 드림) · 간판 띠 · 네온 줄 · 2층 이상이면 돌출 간판. 큰 유리창 구멍은 펼치기가 낸다. */
		void Storefront(FEmitter& E, const FFrame& F)
		{
			const int32 Seed = F.Root->Line;
			const double ZA = FMath::Min(3.0, F.H - 0.45);
			const double Depth = 1.4;
			const double Tilt = 16.0;
			const double Cos = FMath::Cos(FMath::DegreesToRadians(Tilt)), Sin = FMath::Sin(FMath::DegreesToRadians(Tilt));
			const double Width = F.W - 0.6;
			// 남쪽(−Y)으로 내려가야 하므로 Roll이 음수(+Roll은 +Y가 내려간다)
			E.Box(ELBShapeKind::Trim, FVector(0.0, -F.D * 0.5 - Depth * Cos * 0.5, ZA - Depth * Sin * 0.5), FVector(Width, Depth, 0.06), AccentColor(Seed), 0.0, 0.0, -Tilt);
			E.Up(ELBShapeKind::Trim, 0.0, -F.D * 0.5 - Depth * Cos, ZA - Depth * Sin - 0.25, Width, 0.04, 0.25, AccentColor(Seed));
			const double SignZ = ZA + 0.1;
			const double SignH = FMath::Max(0.4, F.H - SignZ - 0.12);
			E.Up(ELBShapeKind::Trim, 0.0, -F.D * 0.5 - 0.1, SignZ, F.W - 0.4, 0.2, SignH, AccentColor(Seed + 1));
			E.Up(ELBShapeKind::Trim, 0.0, -F.D * 0.5 - 0.22, SignZ + 0.06, F.W - 1.2, 0.04, 0.07, NeonMaterial);
			if (F.Floors >= 2)
			{
				const double Height = FMath::Min(3.4, (F.Floors - 1) * F.H - 0.6);
				E.Up(ELBShapeKind::Trim, F.W * 0.5 - 0.9, -F.D * 0.5 - 0.6, F.H + 0.3, 0.22, 0.95, Height, AccentColor(Seed + 2));
				E.Up(ELBShapeKind::Trim, F.W * 0.5 - 0.9, -F.D * 0.5 - 0.6, F.H + 0.3 + Height, 0.24, 0.97, 0.06, NeonMaterial);
			}
		}

		/** 주유소 — 건물 남쪽 4m 앞에 캐노피(9m 깊이) · 기둥 둘 · 주유기 섬 둘 · 가격 기둥. 캐노피 · 기둥 · 주유기는 충돌(엄폐가 된다). */
		void Canopy(FEmitter& E, const FFrame& F)
		{
			const double Gap = 4.0, Depth = 9.0;
			const double Width = FMath::Max(F.W, 12.0) + 2.0;
			const double CY = -F.D * 0.5 - Gap - Depth * 0.5;
			const double ZB = 4.8;
			E.Clear(TEXT("Room"), 0.0, CY, 0.0, Width, Depth, ZB);
			E.Up(ELBShapeKind::Block, 0.0, CY, ZB, Width, Depth, 0.9, TEXT("Plaster"));
			const FName Stripe = AccentColor(F.Root->Line);
			E.Up(ELBShapeKind::Trim, 0.0, CY - Depth * 0.5 - 0.03, ZB + 0.4, Width + 0.08, 0.06, 0.32, Stripe);
			E.Up(ELBShapeKind::Trim, 0.0, CY + Depth * 0.5 + 0.03, ZB + 0.4, Width + 0.08, 0.06, 0.32, Stripe);
			E.Up(ELBShapeKind::Trim, -Width * 0.5 - 0.03, CY, ZB + 0.4, 0.06, Depth, 0.32, Stripe);
			E.Up(ELBShapeKind::Trim, Width * 0.5 + 0.03, CY, ZB + 0.4, 0.06, Depth, 0.32, Stripe);
			for (const double Sign : { 1.0, -1.0 })
			{
				const double X = Sign * Width * 0.25;
				E.Up(ELBShapeKind::Trim, X, CY, ZB - 0.03, Width * 0.3, 1.2, 0.03, NeonMaterial);
				E.Up(ELBShapeKind::Block, X, CY, 0.0, 1.4, 5.6, 0.22, TEXT("Concrete"));
				E.Up(ELBShapeKind::Block, X, CY, 0.22, 0.45, 0.45, ZB - 0.22, TEXT("Metal"));
				for (const double End : { 1.0, -1.0 })
				{
					E.Up(ELBShapeKind::Block, X, CY + End * 1.7, 0.22, 0.7, 1.0, 1.75, Stripe);
					E.Up(ELBShapeKind::Trim, X, CY + End * 1.7, 1.2, 0.74, 1.04, 0.3, GlassMaterial());
				}
			}
			// 가격 기둥(길가 모서리)
			const double PX = Width * 0.5 + 2.0, PY = CY - Depth * 0.5 + 0.5;
			E.Up(ELBShapeKind::Block, PX, PY, 0.0, 0.35, 0.35, 4.0, TEXT("Metal"));
			E.Up(ELBShapeKind::Trim, PX, PY, 4.0, 2.0, 0.3, 2.8, Stripe);
			E.Up(ELBShapeKind::Trim, PX, PY - 0.17, 4.3, 1.6, 0.04, 1.6, GlassMaterial());
			E.Up(ELBShapeKind::Trim, PX, PY - 0.17, 6.5, 1.8, 0.04, 0.08, NeonMaterial);
		}

		/** 담 · 대문 — 충돌 벽(앉으면 숨는 높이), 대문은 남쪽 문 앞. 앞마당에 덤불 둘. */
		void Yard(FEmitter& E, const FFrame& F, const FStyle& S)
		{
			const double T = 0.25;
			const double H = S.YardHeight;
			const FName Mat = S.YardMaterial.IsNone() ? FName(TEXT("Brick")) : S.YardMaterial;
			const double XW = -F.W * 0.5 - S.Yard, XE = F.W * 0.5 + S.Yard;
			const double YS = -F.D * 0.5 - S.Yard * 2.0, YN = F.D * 0.5 + S.Yard;
			const double Gate = F.bSouthDoor ? FMath::Clamp(F.SouthDoorAt, XW + 2.0, XE - 2.0) : 0.0;
			const double GateHalf = 1.6;
			auto WallRun = [&](double AX, double AY, double BX, double BY)
			{
				const bool bAlongX = FMath::Abs(BX - AX) > FMath::Abs(BY - AY);
				const double Len = bAlongX ? FMath::Abs(BX - AX) : FMath::Abs(BY - AY);
				if (Len < 0.3)
				{
					return;
				}
				const double CX = (AX + BX) * 0.5, CY = (AY + BY) * 0.5;
				E.Up(ELBShapeKind::Wall, CX, CY, 0.0, bAlongX ? Len : T, bAlongX ? T : Len, H, Mat);
				E.Up(ELBShapeKind::Trim, CX, CY, H, bAlongX ? Len + 0.06 : T + 0.1, bAlongX ? T + 0.1 : Len + 0.06, 0.08, F.LedgeMaterial);
			};
			WallRun(XW, YS, Gate - GateHalf, YS);
			WallRun(Gate + GateHalf, YS, XE, YS);
			WallRun(XW, YN, XE, YN);
			WallRun(XW, YS + T * 0.5, XW, YN - T * 0.5);
			WallRun(XE, YS + T * 0.5, XE, YN - T * 0.5);
			for (const double Sign : { 1.0, -1.0 })
			{
				E.Up(ELBShapeKind::Trim, Gate + Sign * (GateHalf + 0.2), YS, 0.0, 0.4, 0.4, H + 0.3, Mat);
			}
			E.Clear(TEXT("Door"), Gate, YS, 0.0, GateHalf * 2.0, T + 2.4, 2.3);
			E.Prop(TEXT("Bush"), XW + S.Yard * 0.6, YS + S.Yard * 0.7, 0.0, 30.0, 0.9);
			E.Prop(TEXT("Bush"), XE - S.Yard * 0.6, YS + S.Yard * 0.7, 0.0, 120.0, 0.8);
		}

		/** 현관 처마 — 문 위로 기운 판 + 기둥 둘 + 얕은 마루판(장식, 4cm). */
		void Porch(FEmitter& E, const FFrame& F, FName RoofMaterial)
		{
			const double X = F.bSouthDoor ? F.SouthDoorAt : 0.0;
			const double Width = FMath::Min(F.W * 0.5, 6.0);
			const double Depth = 2.2;
			const double Tilt = 12.0;
			const double Cos = FMath::Cos(FMath::DegreesToRadians(Tilt)), Sin = FMath::Sin(FMath::DegreesToRadians(Tilt));
			const double ZW = FMath::Min(F.H - 0.15, 3.0);
			E.Box(ELBShapeKind::Trim, FVector(X, -F.D * 0.5 - Depth * Cos * 0.5, ZW - Depth * Sin * 0.5 + 0.05), FVector(Width + 0.4, Depth + 0.1, 0.1), RoofMaterial, 0.0, 0.0, -Tilt);
			const double PostTop = ZW - (Depth - 0.2) * Sin;
			for (const double Sign : { 1.0, -1.0 })
			{
				E.Up(ELBShapeKind::Trim, X + Sign * (Width * 0.5 - 0.1), -F.D * 0.5 - Depth + 0.2, 0.0, 0.18, 0.18, PostTop, TEXT("Wood"));
			}
			E.Up(ELBShapeKind::Trim, X, -F.D * 0.5 - Depth * 0.5, 0.0, Width, Depth, 0.04, TEXT("Wood"));
		}

		/**
		 * **필로티** — 펼치기는 이미 한 층 높이 올린 뿌리로 건물을 세웠다(`Root.Z`가 필로티 위). 여기서: 기둥, 바닥판(계단이 올라오는 B줄은 구멍),
		 * 땅에서 올라오는 계단 한 줄(B줄, 서쪽으로 — 홀수 층과 같은 무늬라 1층 바닥의 A줄 계단과 안 겹친다), 계단실 벽 · 입구, 주차 선.
		 * 펼치기가 낸 1층 5cm 바닥판은 그 구멍을 덮어서 넷으로 다시 자르고, 발자국 칸(기초)은 땅으로 내린다 — 안 내리면 기초가 필로티를 콘크리트로 채운다.
		 */
		void Pilotis(FEmitter& E, const FFrame& F, double P, TArray<FLBShape>& Out, TArray<FString>& Warnings)
		{
			const FLBShape& Root = *F.Root;
			for (int32 Index = F.FirstPiece; Index < Out.Num(); ++Index)
			{
				FLBShape& Piece = Out[Index];
				if (Piece.Kind == ELBShapeKind::Clear && Piece.ActorKind == TEXT("Footprint"))
				{
					Piece.Z -= P;
				}
			}
			const double HoleS = F.LaneB - F.LaneWidth * 0.5, HoleN = F.LaneB + F.LaneWidth * 0.5;
			if (!F.bStairs)
			{
				Warnings.Add(FString::Printf(TEXT("%d째 줄: 필로티 건물이 좁아 계단이 없다 — 위층에 오를 길이 없다"), Root.Line));
			}
			else
			{
				// 1층 5cm 바닥판(펼치기가 맨 먼저 낸 판) → 구멍 둘레 넷
				int32 SlabIndex = INDEX_NONE;
				for (int32 Index = F.FirstPiece; Index < Out.Num() && SlabIndex == INDEX_NONE; ++Index)
				{
					const FLBShape& Piece = Out[Index];
					SlabIndex = Piece.Kind == ELBShapeKind::Platform && FMath::IsNearlyEqual(Piece.Z, Root.Z, 0.001) && Piece.Size.Z < 0.1 ? Index : INDEX_NONE;
				}
				FName FloorMat = TEXT("Wood");
				if (SlabIndex >= F.FirstPiece)
				{
					FloorMat = Out[SlabIndex].Material;
					Out.RemoveAt(SlabIndex);
				}
				const double L = -F.InnerW * 0.5, R = F.InnerW * 0.5, S = -F.InnerD * 0.5, N = F.InnerD * 0.5;
				E.Up(ELBShapeKind::Platform, 0.0, (S + HoleS) * 0.5, 0.0, F.InnerW, HoleS - S, 0.05, FloorMat);
				E.Up(ELBShapeKind::Platform, 0.0, (HoleN + N) * 0.5, 0.0, F.InnerW, N - HoleN, 0.05, FloorMat);
				E.Up(ELBShapeKind::Platform, (L + F.X0) * 0.5, F.LaneB, 0.0, F.X0 - L, F.LaneWidth, 0.05, FloorMat);
				E.Up(ELBShapeKind::Platform, (F.X1 + R) * 0.5, F.LaneB, 0.0, R - F.X1, F.LaneWidth, 0.05, FloorMat);
			}
			// 바닥판(구조, 30cm) — 필로티 천장. 계단 구멍은 비운다
			{
				const double Z = -0.3;
				const double L = -F.W * 0.5, R = F.W * 0.5, S = -F.D * 0.5, N = F.D * 0.5;
				if (F.bStairs)
				{
					E.Up(ELBShapeKind::Platform, 0.0, (S + HoleS) * 0.5, Z, F.W, HoleS - S, 0.3, F.LedgeMaterial);
					E.Up(ELBShapeKind::Platform, 0.0, (HoleN + N) * 0.5, Z, F.W, N - HoleN, 0.3, F.LedgeMaterial);
					E.Up(ELBShapeKind::Platform, (L + F.X0) * 0.5, F.LaneB, Z, F.X0 - L, F.LaneWidth, 0.3, F.LedgeMaterial);
					E.Up(ELBShapeKind::Platform, (F.X1 + R) * 0.5, F.LaneB, Z, R - F.X1, F.LaneWidth, 0.3, F.LedgeMaterial);
				}
				else
				{
					E.Up(ELBShapeKind::Platform, 0.0, 0.0, Z, F.W, F.D, 0.3, F.LedgeMaterial);
				}
			}
			// 기둥 — 계단실(북쪽 띠) 밖의 둘레 · 가운데, 4.5m 남짓마다
			const double HallY0 = F.bStairs ? F.HallSouth - F.Wall : F.D * 0.5;
			const int32 Spans = FMath::Max(1, FMath::RoundToInt(F.W / 4.5));
			for (int32 I = 0; I <= Spans; ++I)
			{
				const double X = -F.W * 0.5 + 0.25 + I * (F.W - 0.5) / Spans;
				for (const double Y : { -F.D * 0.5 + 0.25, (-F.D * 0.5 + HallY0) * 0.5 })
				{
					E.Up(ELBShapeKind::Block, X, Y, -P, 0.45, 0.45, P - 0.3, TEXT("Concrete"));
				}
			}
			// 주차 선(흰 줄, 2cm)
			for (int32 I = 0; I <= Spans; ++I)
			{
				const double X = -F.W * 0.5 + 0.25 + I * (F.W - 0.5) / Spans;
				E.Up(ELBShapeKind::Trim, X, (-F.D * 0.5 + HallY0) * 0.5 - 0.5, -P, 0.1, HallY0 + F.D * 0.5 - 1.6, 0.02, TEXT("Plaster"));
			}
			if (!F.bStairs)
			{
				return;
			}
			// 땅 → 1층 계단(B줄, 동쪽 끝에서 서쪽으로 오른다)
			const int32 Steps = FMath::Max(1, FMath::RoundToInt((F.X1 - F.X0) / F.StepRun));
			const double Rise = P / Steps;
			for (int32 Step = 0; Step < Steps; ++Step)
			{
				const double X = F.X1 - (Step + 0.5) * F.StepRun;
				E.Up(ELBShapeKind::Block, X, F.LaneB, -P, F.StepRun, F.LaneWidth, (Step + 1) * Rise, F.StairMaterial);
			}
			// 계단실 벽 — 북 · 동 · 서는 바깥벽 줄, 남은 복도 칸막이 줄에 입구(동쪽 층계참 앞, 1.4m)
			const double YWall = F.HallSouth - F.Wall * 0.5;
			const double Entrance = (F.X1 + F.InnerW * 0.5) * 0.5;
			const double WallH = P - 0.3;
			E.Up(ELBShapeKind::Wall, 0.0, F.D * 0.5 - F.Wall * 0.5, -P, F.W, F.Wall, WallH, F.WallMaterial);
			for (const double Sign : { 1.0, -1.0 })
			{
				E.Up(ELBShapeKind::Wall, Sign * (F.W * 0.5 - F.Wall * 0.5), (YWall + F.D * 0.5 - F.Wall) * 0.5, -P, F.Wall, F.D * 0.5 - F.Wall - YWall, WallH, F.WallMaterial);
			}
			const double L = -F.InnerW * 0.5, R = F.InnerW * 0.5;
			E.Up(ELBShapeKind::Wall, (L + Entrance - 0.7) * 0.5, YWall, -P, Entrance - 0.7 - L, F.Wall, WallH, F.WallMaterial);
			E.Up(ELBShapeKind::Wall, (Entrance + 0.7 + R) * 0.5, YWall, -P, R - Entrance - 0.7, F.Wall, WallH, F.WallMaterial);
			E.Up(ELBShapeKind::Wall, Entrance, YWall, -P + 2.3, 1.4, F.Wall, WallH - 2.3, F.WallMaterial);
			E.Clear(TEXT("Door"), Entrance, YWall, -P, 1.4, F.Wall + 2.4, 2.3);
			E.Clear(TEXT("Stair"), 0.0, (F.HallSouth + F.InnerD * 0.5) * 0.5, -P, F.InnerW, F.InnerD * 0.5 - F.HallSouth, P + 2.0);
		}
	}

	bool StyleForType(const FString& Type, FStyle& Out)
	{
		FStyle S;
		if (Type == TEXT("aptblock"))
		{
			// 판상형 아파트 — 15층(들어가는 층 3 + 껍데기 12), 남향 발코니 줄, 북쪽 계단실 탑, 옥상 물탱크
			S.Roof = TEXT("parapet");
			S.ShellFloors = 12;
			S.bBalconies = true;
			S.bStairCores = true;
			S.bWaterTank = true;
		}
		else if (Type == TEXT("villa"))
		{
			// 필로티 빌라(다세대) — 1층 주차장 기둥 + 3개 층, 평지붕 난간 · 물탱크
			S.Roof = TEXT("parapet");
			S.Pilotis = 1.0;
			S.bWaterTank = true;
		}
		else if (Type == TEXT("detached"))
		{
			// 단독 주택 — 박공(33°) · 처마 60cm · 굴뚝 · 담과 앞마당
			S.Roof = TEXT("gable");
			S.RoofPitch = 33.0;
			S.Eave = 0.6;
			S.RoofMaterial = TEXT("ContainerRed");
			S.bChimney = true;
			S.Yard = 1.8;
			S.YardHeight = 1.5;
			S.YardMaterial = TEXT("Brick");
		}
		else if (Type == TEXT("bungalow"))
		{
			// 단층 주택 — 모임 지붕(26°) · 깊은 처마 · 현관 처마
			S.Roof = TEXT("hip");
			S.RoofPitch = 26.0;
			S.Eave = 0.7;
			S.RoofMaterial = TEXT("ContainerBlue");
			S.bPorch = true;
		}
		else if (Type == TEXT("storefront"))
		{
			// 상가 건물 — 1층 가게 앞 유리 · 차양 · 간판 띠 · 돌출 간판, 평지붕 난간 · 물탱크
			S.Roof = TEXT("parapet");
			S.bStorefront = true;
			S.bWaterTank = true;
		}
		else if (Type == TEXT("gasstation"))
		{
			// 주유소 편의점 — 가게 앞 + 캐노피 · 주유기
			S.Roof = TEXT("parapet");
			S.bStorefront = true;
			S.bCanopy = true;
		}
		else if (Type == TEXT("quonset"))
		{
			// 아치 지붕 창고(퀀셋 · 격납고)
			S.Roof = TEXT("arch");
			S.RoofMaterial = TEXT("Metal");
		}
		else if (Type == TEXT("adobe"))
		{
			// 중동 평지붕 집 — 옥상에 오르고(난간은 펼치기가) · 물통 · 철근 · 흙벽 담
			S.bRebar = true;
			S.bRoofAccess = true;
			S.Yard = 2.0;
			S.YardHeight = 2.0;
			S.YardMaterial = TEXT("Adobe");
		}
		else
		{
			return false;
		}
		Out = S;
		return true;
	}

	void Decorate(const FFrame& F, const FStyle& S, TArray<FLBShape>& Out, TArray<FString>& Warnings)
	{
		if (S.IsEmpty() || !F.Root)
		{
			return;
		}
		FEmitter E(*F.Root, Out);
		if (S.Pilotis > 0.0)
		{
			Pilotis(E, F, F.H, Out, Warnings);
		}
		TArray<double> CoreXs;
		const int32 Total = F.Floors + FMath::Max(0, S.ShellFloors);
		const double ZWall = Total * F.H;
		if (S.bStairCores)
		{
			const int32 Cores = FMath::Max(1, FMath::RoundToInt(F.W / 22.0));
			for (int32 K = 0; K < Cores; ++K)
			{
				CoreXs.Add(-F.W * 0.5 + (K + 0.5) * F.W / Cores);
			}
		}
		if (S.ShellFloors > 0)
		{
			Shell(E, F, S, CoreXs);
		}
		if (S.bBalconies)
		{
			Balconies(E, F, S);
		}
		// 계단실 탑(북쪽 밖, 땅부터 옥상 위 2.6m) — 판상형 아파트의 북쪽 실루엣. 충돌(벽처럼 막는다)
		for (int32 K = 0; K < CoreXs.Num(); ++K)
		{
			const double X = CoreXs[K];
			const double Top = ZWall + 0.3 + 2.6;
			E.Up(ELBShapeKind::Block, X, F.D * 0.5 + 1.2, 0.0, 3.2, 2.4, Top, F.WallMaterial);
			E.Up(ELBShapeKind::Trim, X, F.D * 0.5 + 2.42, 1.4, 0.9, 0.04, Top - 2.4, GlassMaterial());
			E.Up(ELBShapeKind::Trim, X, F.D * 0.5 + 1.2, Top, 3.4, 2.6, 0.15, F.LedgeMaterial);
			if (K == 0 && S.bWaterTank)
			{
				WaterTank(E, X, F.D * 0.5 + 1.2, Top + 0.15);
			}
		}
		if (S.bStorefront)
		{
			Storefront(E, F);
		}
		if (S.bCanopy)
		{
			Canopy(E, F);
		}
		const FName RoofMat = S.RoofMaterial.IsNone() ? F.RoofMaterial : S.RoofMaterial;
		if (S.bPorch)
		{
			Porch(E, F, RoofMat);
		}
		if (S.Yard > 0.0)
		{
			Yard(E, F, S);
		}
		if (!F.bRoof)
		{
			return;
		}
		const double ZTop = ZWall + 0.3;
		if (S.Roof == TEXT("gable") || S.Roof == TEXT("hip") || S.Roof == TEXT("arch"))
		{
			FRoof R{ E };
			R.bSwap = F.D > F.W;
			R.Lu = R.bSwap ? F.D : F.W;
			R.Dv = R.bSwap ? F.W : F.D;
			R.ZTop = ZTop;
			if (S.Roof == TEXT("gable"))
			{
				Gable(R, F, S.RoofPitch, S.Eave, RoofMat, S.bChimney);
			}
			else if (S.Roof == TEXT("hip"))
			{
				Hip(R, F, S.RoofPitch, S.Eave, RoofMat);
			}
			else
			{
				Arch(R, F, RoofMat);
			}
		}
		else if (S.Roof == TEXT("parapet") && !F.bRoofAccess)
		{
			Parapet(E, F, ZTop, 0.9);
		}
		if (S.bWaterTank && CoreXs.Num() == 0)
		{
			WaterTank(E, F.W * 0.22, F.D * 0.05, ZTop);
		}
		if (S.bRebar)
		{
			// 옥상 귀퉁이 기둥 철근 — 위층을 더 올릴 셈으로 남겨 둔 것(중동 · 남아시아 주택의 흔한 실루엣). 오르는 옥상이라 사람 키를 안 넘긴다
			for (const double SX : { 1.0, -1.0 })
			{
				for (const double SY : { 1.0, -1.0 })
				{
					const double X = SX * (F.W * 0.5 - 0.45), Y = SY * (F.D * 0.5 - 0.45);
					E.Up(ELBShapeKind::Trim, X, Y, ZTop, 0.4, 0.4, 0.35, TEXT("Concrete"));
					for (int32 Bar = 0; Bar < 4; ++Bar)
					{
						E.Up(ELBShapeKind::Trim, X + (Bar % 2 ? 0.12 : -0.12), Y + (Bar / 2 ? 0.12 : -0.12), ZTop + 0.35, 0.03, 0.03, 0.8 + 0.1 * Bar, TEXT("Metal"));
					}
				}
			}
			if (F.bRoofAccess)
			{
				E.Prop(TEXT("BarrelBlue"), F.W * 0.5 - 1.1, -F.D * 0.5 + 1.1, ZTop, 0.0, 1.0);
				E.Prop(TEXT("BarrelBlue"), F.W * 0.5 - 2.0, -F.D * 0.5 + 1.0, ZTop, 40.0, 1.0);
			}
		}
	}
}
