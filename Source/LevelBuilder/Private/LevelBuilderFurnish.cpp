// Forge · LevelBuilder — 건물 실내 가구(`furnish=`)와 건물 종류(`type=`).
//
// 예전엔 `LevelBuilderSpec.cpp`의 건물 펼치기 안에 다섯 종류가 한 덩어리로 있었다. 종류를 열둘로 늘리며(대기열 79 — 사용자 "건물 내부가 이상하다 ·
// 건물 종류 10개쯤") 방마다 쓰임(거실 · 부엌 · 침실 · 교실 …)을 고르는 표가 되었고, 큰 파일을 더 키우지 않으려고 따로 둔다.

#include "LevelBuilderFurnish.h"

namespace LBFurnish
{
	namespace
	{
		struct FPiece
		{
			const TCHAR* Prop;
			/** 벽을 따라 차지하는 길이(m). */
			double Along;
			/** 벽에서 방 안으로 차지하는 깊이(m). */
			double Depth;
			/** 책상 앞 의자. */
			bool bChair = false;
			/** 방에 하나만(계산대 · 칠판 · 선생님 책상). */
			bool bOnce = false;
			/** 침대 옆 가림막(진료소). */
			bool bScreen = false;
			/** 메쉬를 더 돌린다(도) — 탁자는 긴 쪽이 X라 그대로 두면 벽에서 방 안으로 1.6m 튀어나왔다. */
			double YawAdd = 0.0;
		};

		/** 방 가운데를 채우는 법. */
		enum class ECenter : uint8
		{
			None,
			Table,
			Desk,
			MachineRows,
			ShelfRows,
			ShopRows,
			SchoolRows,
			PewRows,
			HayClusters,
			GarageBays,
		};

		struct FPlan
		{
			TArray<FPiece> Low;
			TArray<FPiece> Tall;
			ECenter Center = ECenter::None;
			bool bForklift = false;
			/**
			 * **꾸밈 · 등**(대기열 82 — 사용자 "건물내부 디테일이나 라이트"). 가구만 있는 방은 벽이 비어 어느 건물이나 같아 보였다 — 종류마다 벽에 거는 것
			 * (액자 · 시계 · 게시판 · 화이트보드 · 벽 선반), 깔개, 공장류 천장 배관, 천장 등. 모두 부딪히지 않는다(설정 `Props`).
			 */
			TArray<const TCHAR*> Decor;
			bool bRug = false;
			bool bPipes = false;
			/** 천장 등 메쉬(`LampHome` · `LampTube` · `LampShop`) — 비우면 없음. */
			const TCHAR* Lamp = nullptr;
		};

		/** 벽에 거는 것의 반폭(m) — 메쉬 크기(`cb_props_interior.py`). */
		double DecorHalfWidth(const TCHAR* Prop)
		{
			const FString Name(Prop);
			if (Name == TEXT("Whiteboard")) { return 0.92; }
			if (Name == TEXT("CorkBoard")) { return 0.63; }
			if (Name == TEXT("WallShelf")) { return 0.5; }
			if (Name == TEXT("Picture2")) { return 0.4; }
			if (Name == TEXT("Picture")) { return 0.25; }
			return 0.17;
		}

		/** 종류마다 꾸밈 · 등 — `PlanFor`가 가구를 고른 뒤 덧붙인다(가구 표와 섞으면 표가 읽기 어려워진다). */
		void AddDressing(FPlan& Plan, const FString& Style, int32 Floor)
		{
			if (Style == TEXT("house") || Style == TEXT("apartment"))
			{
				Plan.Lamp = TEXT("LampHome");
				Plan.Decor = { TEXT("Picture"), TEXT("WallClock"), TEXT("Picture2"), TEXT("WallShelf") };
				// 부엌(가운데 탁자 + 조리대가 높은 벽)에는 깔개를 안 깐다
				Plan.bRug = !(Plan.Tall.Num() > 0 && FCString::Strcmp(Plan.Tall[0].Prop, TEXT("KitchenUnit")) == 0 && Plan.Low.Num() == 0);
			}
			else if (Style == TEXT("office")) { Plan.Lamp = TEXT("LampTube"); Plan.Decor = { TEXT("Whiteboard"), TEXT("CorkBoard"), TEXT("WallClock"), TEXT("Picture2") }; }
			else if (Style == TEXT("shop")) { Plan.Lamp = Floor > 0 ? TEXT("LampShop") : TEXT("LampTube"); Plan.Decor = { TEXT("WallClock"), TEXT("WallShelf") }; }
			else if (Style == TEXT("school")) { Plan.Lamp = TEXT("LampTube"); Plan.Decor = { TEXT("CorkBoard"), TEXT("WallClock"), TEXT("WallShelf") }; }
			else if (Style == TEXT("clinic")) { Plan.Lamp = TEXT("LampTube"); Plan.Decor = { TEXT("CorkBoard"), TEXT("WallClock"), TEXT("Picture") }; }
			else if (Style == TEXT("church")) { Plan.Lamp = TEXT("LampShop"); Plan.Decor = { TEXT("Picture"), TEXT("Picture2") }; }
			else if (Style == TEXT("barn")) { Plan.Lamp = TEXT("LampShop"); }
			else if (Style == TEXT("garage")) { Plan.Lamp = TEXT("LampShop"); Plan.Decor = { TEXT("CorkBoard"), TEXT("WallShelf") }; Plan.bPipes = true; }
			else if (Style == TEXT("warehouse")) { Plan.Lamp = TEXT("LampShop"); Plan.bPipes = true; }
			else if (Style == TEXT("factory")) { Plan.Lamp = TEXT("LampShop"); Plan.Decor = { TEXT("CorkBoard") }; Plan.bPipes = true; }
			else if (Style == TEXT("barracks")) { Plan.Lamp = TEXT("LampTube"); Plan.Decor = { TEXT("CorkBoard"), TEXT("WallShelf"), TEXT("WallClock") }; }
		}

		// 자주 쓰는 가구 — 크기는 `cb_props.py`의 메쉬(벽을 따라 · 방 안으로)
		const FPiece Bed{ TEXT("Bed"), 0.95, 2.05 };
		const FPiece Sofa{ TEXT("Sofa"), 2.0, 0.9 };
		const FPiece DeskChair{ TEXT("Desk"), 1.4, 0.7, true };
		const FPiece Cabinet{ TEXT("Cabinet"), 1.0, 0.45 };
		const FPiece Locker{ TEXT("Locker"), 1.2, 0.5 };
		const FPiece TVStand{ TEXT("TVStand"), 1.4, 0.4 };
		const FPiece Kitchen{ TEXT("KitchenUnit"), 2.0, 0.6 };
		const FPiece Fridge{ TEXT("Fridge"), 0.7, 0.7 };
		const FPiece Workbench{ TEXT("Workbench"), 2.0, 0.8 };
		const FPiece Crate{ TEXT("Crate"), 0.8, 0.8 };
		const FPiece CrateLong{ TEXT("CrateLong"), 0.6, 1.3 };
		const FPiece Pallets{ TEXT("Pallets"), 1.0, 1.2 };
		const FPiece Barrel{ TEXT("BarrelOlive"), 0.6, 0.6 };
		const FPiece Shelving{ TEXT("Shelving"), 2.0, 0.6 };

		/**
		 * **방마다 쓰임** — 집은 1층이 거실 · 부엌, 윗층이 침실(한 층에 다 섞으면 침대 옆에 냉장고가 섰다). 창 있는 벽에는 낮은 것(Low), 창 없는 벽 ·
		 * 칸막이에는 높은 것(Tall) — 장이 창을 막으면 창 싸움이 없어진다. 부엌 조리대는 위 찬장(2.1m)이 있어 높은 것이다.
		 */
		FPlan PlanFor(const FString& Style, int32 Floor, int32 RoomIndex, int32 RoomCount)
		{
			FPlan Plan;
			const bool bSplit = RoomCount > 1;
			auto Living = [&]() { Plan.Low = { Sofa, TVStand, DeskChair }; Plan.Tall = { Cabinet }; Plan.Center = ECenter::Table; };
			auto KitchenRoom = [&]() { Plan.Low = {}; Plan.Tall = { Kitchen, Fridge, Cabinet }; Plan.Center = ECenter::Table; };
			auto Bedroom = [&]() { Plan.Low = { Bed, DeskChair }; Plan.Tall = { Cabinet }; Plan.Center = ECenter::None; };
			auto Storage = [&]() { Plan.Low = { Crate, CrateLong, Barrel }; Plan.Tall = { Shelving }; Plan.Center = ECenter::None; };
			if (Style == TEXT("house"))
			{
				if (Floor > 0) { Bedroom(); }
				else if (!bSplit) { Plan.Low = { Sofa, TVStand }; Plan.Tall = { Kitchen, Fridge, Cabinet }; Plan.Center = ECenter::Table; }
				else if (RoomIndex == 0) { Living(); }
				else { KitchenRoom(); }
			}
			else if (Style == TEXT("apartment"))
			{
				// 층마다 한 집 — 넓으면 거실 겸 부엌 + 침실, 좁으면 원룸
				if (!bSplit) { Plan.Low = { Bed, Sofa, TVStand }; Plan.Tall = { Kitchen, Fridge, Cabinet }; Plan.Center = ECenter::Table; }
				else if (RoomIndex == 0) { Plan.Low = { Sofa, TVStand }; Plan.Tall = { Kitchen, Fridge }; Plan.Center = ECenter::Table; }
				else { Bedroom(); }
			}
			else if (Style == TEXT("office")) { Plan.Low = { DeskChair }; Plan.Tall = { Cabinet, Locker }; Plan.Center = ECenter::Desk; }
			else if (Style == TEXT("barracks")) { Plan.Low = { Bed }; Plan.Tall = { Locker }; Plan.Center = ECenter::Table; }
			else if (Style == TEXT("factory")) { Plan.Low = { Workbench, Crate }; Plan.Tall = { Shelving, Locker }; Plan.Center = ECenter::MachineRows; Plan.bForklift = Floor == 0; }
			else if (Style == TEXT("warehouse")) { Plan.Low = { Pallets, CrateLong, Barrel, Crate }; Plan.Tall = { Shelving }; Plan.Center = ECenter::ShelfRows; Plan.bForklift = Floor == 0; }
			else if (Style == TEXT("shop"))
			{
				// 1층이 가게, 윗층은 창고
				if (Floor > 0) { Storage(); }
				else { Plan.Low = { { TEXT("Counter"), 2.0, 0.6, false, true }, { TEXT("Table"), 1.6, 0.9, false, false, false, 90.0 } }; Plan.Tall = { { TEXT("Cooler"), 1.2, 0.75 }, { TEXT("ShopShelf"), 2.0, 0.9 } }; Plan.Center = ECenter::ShopRows; }
			}
			else if (Style == TEXT("school"))
			{
				Plan.Low = { { TEXT("Desk"), 1.4, 0.7, true, true } };
				Plan.Tall = { { TEXT("Blackboard"), 3.0, 0.1, false, true }, Locker, Cabinet };
				Plan.Center = ECenter::SchoolRows;
			}
			else if (Style == TEXT("clinic"))
			{
				Plan.Low = { { TEXT("HospitalBed"), 1.45, 2.1, false, false, true } };
				Plan.Tall = { { TEXT("MedCabinet"), 1.0, 0.45 }, Cabinet };
				Plan.Center = ECenter::Desk;
			}
			else if (Style == TEXT("church")) { Plan.Low = {}; Plan.Tall = { Cabinet }; Plan.Center = ECenter::PewRows; }
			else if (Style == TEXT("barn")) { Plan.Low = { { TEXT("HayBale"), 1.25, 1.2 }, Crate, Barrel }; Plan.Tall = { { TEXT("HayBale"), 1.25, 1.2 }, Pallets, Shelving }; Plan.Center = ECenter::HayClusters; }
			else if (Style == TEXT("garage"))
			{
				Plan.Low = { Workbench, { TEXT("Tires"), 0.9, 0.9 }, { TEXT("ToolChest"), 1.0, 0.5 } };
				Plan.Tall = { { TEXT("ToolChest"), 1.0, 0.5 }, Shelving, Locker };
				Plan.Center = ECenter::GarageBays;
			}
			AddDressing(Plan, Style, Floor);
			return Plan;
		}

		const TCHAR* const Styles[] = { TEXT("house"), TEXT("apartment"), TEXT("office"), TEXT("shop"), TEXT("school"), TEXT("clinic"), TEXT("church"),
			TEXT("barn"), TEXT("garage"), TEXT("warehouse"), TEXT("factory"), TEXT("barracks") };
	}

	bool IsKnownStyle(const FString& Style)
	{
		for (const TCHAR* Known : Styles)
		{
			if (Style == Known)
			{
				return true;
			}
		}
		return false;
	}

	FString KnownStyles()
	{
		FString Text;
		for (const TCHAR* Known : Styles)
		{
			Text += (Text.IsEmpty() ? TEXT("") : TEXT(" · ")) + FString(Known);
		}
		return Text + TEXT(" · none");
	}

	/**
	 * **겉모습이 다른 새 종류**(대기열 91 — 실내는 옛 열둘 중 하나를 빌린다). 겉모습(지붕 · 담 · 발코니 …)은 `LevelBuilderExterior.cpp`의
	 * `StyleForType`. 층 수는 **들어가는 층**이다(아파트의 위 12층은 껍데기, 빌라는 필로티 위 3층).
	 */
	struct FNewType
	{
		const TCHAR* Name;
		const TCHAR* Furnish;
		int32 Floors;
		double FloorHeight;
		const TCHAR* Wall;
		const TCHAR* Floor;
		const TCHAR* Roof;
		const TCHAR* DoorType;
		const TCHAR* DoorMat;
		const TCHAR* Ceiling;
	};
	static const FNewType NewTypes[] = {
		// 층 높이 2.9 — 한국 아파트 층고(2.8 ~ 3.0). 계단 한 줄 12단(3.6m)이라 14m 폭 안에 든다
		{ TEXT("aptblock"), TEXT("apartment"), 3, 2.9, TEXT("Plaster"), TEXT("Wood"), TEXT("Rock"), TEXT("double"), TEXT("Glass"), nullptr },
		{ TEXT("villa"), TEXT("apartment"), 3, 2.9, TEXT("Brick"), TEXT("Wood"), TEXT("Rock"), TEXT("hinged"), TEXT("Metal"), nullptr },
		{ TEXT("detached"), TEXT("house"), 2, 3.0, TEXT("Plaster"), TEXT("Wood"), TEXT("Rock"), TEXT("hinged"), TEXT("Wood"), nullptr },
		{ TEXT("bungalow"), TEXT("house"), 1, 3.2, TEXT("Brick"), TEXT("Wood"), TEXT("Rock"), TEXT("hinged"), TEXT("Wood"), nullptr },
		{ TEXT("storefront"), TEXT("shop"), 3, 3.6, TEXT("Concrete"), TEXT("Concrete"), TEXT("Rock"), TEXT("double"), TEXT("Glass"), nullptr },
		{ TEXT("gasstation"), TEXT("shop"), 1, 4.0, TEXT("Plaster"), TEXT("Concrete"), TEXT("Rock"), TEXT("sliding"), TEXT("Glass"), nullptr },
		{ TEXT("quonset"), TEXT("warehouse"), 1, 4.5, TEXT("Metal"), TEXT("Concrete"), TEXT("Metal"), TEXT("shutter"), TEXT("Metal"), TEXT("Metal") },
		{ TEXT("adobe"), TEXT("house"), 2, 3.0, TEXT("Adobe"), TEXT("Concrete"), TEXT("Adobe"), TEXT("hinged"), TEXT("Metal"), nullptr },
	};

	FString KnownTypes()
	{
		FString Text = KnownStyles();
		for (const FNewType& Row : NewTypes)
		{
			Text += TEXT(" · ");
			Text += Row.Name;
		}
		return Text;
	}

	/**
	 * **겉모습 기본값** — 종류가 밖에서도 읽히게(층 · 층 높이 · 벽 재질 · 문). 가게는 1층 높은 천장 · 유리 양여닫이, 예배당은 7m 한 층, 헛간은 나무 벽 ·
	 * 함석 지붕 · 흙바닥 · 미닫이, 정비소 · 창고 · 공장은 셔터. 줄에 직접 적은 값이 이긴다.
	 */
	bool TypeDefaults(const FString& Type, FTypeDefaults& Out)
	{
		struct FRow
		{
			const TCHAR* Name;
			int32 Floors;
			double FloorHeight;
			const TCHAR* Wall;
			const TCHAR* Floor;
			const TCHAR* Roof;
			const TCHAR* DoorType;
			const TCHAR* DoorMat;
			int32 Windows;
		};
		static const FRow Rows[] = {
			{ TEXT("house"), 2, 3.2, TEXT("Plaster"), TEXT("Wood"), TEXT("Rock"), TEXT("hinged"), TEXT("Wood"), 1 },
			{ TEXT("apartment"), 4, 3.2, TEXT("Brick"), TEXT("Wood"), TEXT("Rock"), TEXT("double"), TEXT("Wood"), 1 },
			{ TEXT("office"), 3, 3.6, TEXT("Concrete"), TEXT("Concrete"), TEXT("Rock"), TEXT("double"), TEXT("Glass"), 1 },
			{ TEXT("shop"), 1, 4.0, TEXT("Plaster"), TEXT("Concrete"), TEXT("Rock"), TEXT("double"), TEXT("Glass"), 1 },
			{ TEXT("school"), 2, 3.8, TEXT("Brick"), TEXT("Wood"), TEXT("Rock"), TEXT("double"), TEXT("Wood"), 1 },
			{ TEXT("clinic"), 2, 3.5, TEXT("Plaster"), TEXT("Concrete"), TEXT("Rock"), TEXT("sliding"), TEXT("Glass"), 1 },
			{ TEXT("church"), 1, 7.0, TEXT("Block"), TEXT("Concrete"), TEXT("Rock"), TEXT("double"), TEXT("Wood"), 1 },
			{ TEXT("barn"), 1, 5.5, TEXT("Wood"), TEXT("Dirt"), TEXT("Metal"), TEXT("sliding"), TEXT("Wood"), 1 },
			{ TEXT("garage"), 1, 4.5, TEXT("Block"), TEXT("Concrete"), TEXT("Metal"), TEXT("shutter"), TEXT("Metal"), 1 },
			{ TEXT("warehouse"), 1, 6.0, TEXT("Metal"), TEXT("Concrete"), TEXT("Metal"), TEXT("shutter"), TEXT("Metal"), 0 },
			{ TEXT("factory"), 1, 6.0, TEXT("Block"), TEXT("Concrete"), TEXT("Metal"), TEXT("shutter"), TEXT("Metal"), 1 },
			{ TEXT("barracks"), 1, 3.2, TEXT("Concrete"), TEXT("Concrete"), TEXT("Rock"), TEXT("hinged"), TEXT("Metal"), 1 },
		};
		for (const FRow& Row : Rows)
		{
			if (Type == Row.Name)
			{
				Out.Floors = Row.Floors;
				Out.FloorHeight = Row.FloorHeight;
				Out.WallMaterial = Row.Wall;
				Out.FloorMaterial = Row.Floor;
				Out.RoofMaterial = Row.Roof;
				// 함석 지붕 건물은 천장도 그 재질(회벽 천장은 집 · 사무실 결이다), 헛간은 나무 서까래 결
				Out.CeilingMaterial = Type == TEXT("barn") ? FName(TEXT("Wood")) : FCString::Strcmp(Row.Roof, TEXT("Metal")) == 0 ? FName(TEXT("Metal")) : NAME_None;
				Out.DoorType = Row.DoorType;
				Out.DoorMaterial = Row.DoorMat;
				Out.Windows = Row.Windows;
				Out.Furnish = Row.Name;
				return true;
			}
		}
		for (const FNewType& Row : NewTypes)
		{
			if (Type == Row.Name)
			{
				Out.Floors = Row.Floors;
				Out.FloorHeight = Row.FloorHeight;
				Out.WallMaterial = Row.Wall;
				Out.FloorMaterial = Row.Floor;
				Out.RoofMaterial = Row.Roof;
				Out.CeilingMaterial = Row.Ceiling ? FName(Row.Ceiling) : NAME_None;
				Out.DoorType = Row.DoorType;
				Out.DoorMaterial = Row.DoorMat;
				Out.Windows = 1;
				Out.Furnish = Row.Furnish;
				return true;
			}
		}
		return false;
	}

	void Furnish(const FContext& C, TArray<FLBShape>& Out)
	{
		const FLBShape& Root = *C.Root;
		const FRotator Rot(0.0, Root.Yaw, 0.0);
		FString RoomTag;
		FString RoomBox;
		/**
		 * 가구에 **어느 방 것인가**를 적어 둔다(`Furnish` · `Room` · `RoomBox` = 방 남서 · 북동 귀퉁이, 월드 m) — 소품은 액터가 아니라 이 값을 아무도
		 * 안 읽지만, 실내 사진 시험(`roomtour`)이 방 안 귀퉁이에 사진기를 세운다.
		 */
		auto EmitProp = [&](const TCHAR* Prop, double X, double Y, double Z, double LocalYaw)
		{
			FLBShape Piece = Root;
			Piece.Kind = ELBShapeKind::Prop;
			Piece.ActorKind = FName(Prop);
			Piece.Name.Reset();
			Piece.Props.Reset();
			Piece.Props.Add(TEXT("Furnish"), C.Style);
			Piece.Props.Add(TEXT("Room"), RoomTag);
			Piece.Props.Add(TEXT("RoomBox"), RoomBox);
			Piece.Material = NAME_None;
			const FVector World = Rot.RotateVector(FVector(X, Y, 0.0));
			Piece.Center = Root.Center + FVector2D(World.X, World.Y);
			Piece.Size = FVector::OneVector;
			Piece.Z = Root.Z + Z;
			Piece.Yaw = FRotator::NormalizeAxis(Root.Yaw + LocalYaw);
			Piece.bHasYaw = true;
			Out.Add(Piece);
		};

		for (int32 Floor = 0; Floor < C.Floors; ++Floor)
		{
			const double Z0 = Floor * C.FloorHeight + (Floor == 0 ? C.GroundSlab : 0.0);
			const TArray<FVector2D> Doors = C.DoorsOn(Floor);
			const TArray<FRoom> Rooms = C.RoomsOn(Floor);
			auto NearDoor = [&Doors](const FVector2D& Center, double Reach)
			{
				for (const FVector2D& Door : Doors)
				{
					if (FVector2D::Distance(Door, Center) < 1.4 + Reach)
					{
						return true;
					}
				}
				return false;
			};

			for (int32 RoomIndex = 0; RoomIndex < Rooms.Num(); ++RoomIndex)
			{
				const FRoom& Room = Rooms[RoomIndex];
				{
					const FVector A = Rot.RotateVector(FVector(Room.X0, Room.Y0, 0.0));
					const FVector B = Rot.RotateVector(FVector(Room.X1, Room.Y1, 0.0));
					RoomTag = FString::Printf(TEXT("%d:%d:%d"), Root.Line, Floor, RoomIndex);
					RoomBox = FString::Printf(TEXT("%.2f,%.2f,%.2f,%.2f"), Root.Center.X + A.X, Root.Center.Y + A.Y, Root.Center.X + B.X, Root.Center.Y + B.Y);
				}
				const FPlan Plan = PlanFor(C.Style, Floor, RoomIndex, Rooms.Num());
				FRandomStream Random(static_cast<int32>(HashCombine(GetTypeHash(Root.Line), GetTypeHash(Floor * 31 + RoomIndex))));
				TArray<FBox2D> Taken;
				// 이름(글자)으로 — 같은 낱말이라도 글자 상수의 주소는 다를 수 있다
				TSet<FString> UsedOnce;
				auto Free = [&](const FBox2D& Box) { return !Taken.ContainsByPredicate([&Box](const FBox2D& Other) { return Other.Intersect(Box); }); };

				struct FWallRun
				{
					FVector2D From;
					FVector2D To;
					FVector2D Inward;
					bool bTallOk;
				};
				const bool bNoWindows = !C.bWindows;
				const FWallRun Runs[4] = {
					{ { Room.X0, Room.Y0 }, { Room.X1, Room.Y0 }, { 0.0, 1.0 }, bNoWindows },
					{ { Room.X0, Room.Y1 }, { Room.X1, Room.Y1 }, { 0.0, -1.0 }, bNoWindows || C.bNorthInterior },
					{ { Room.X0, Room.Y0 }, { Room.X0, Room.Y1 }, { 1.0, 0.0 }, bNoWindows || Room.bWestInterior },
					{ { Room.X1, Room.Y0 }, { Room.X1, Room.Y1 }, { -1.0, 0.0 }, bNoWindows || Room.bEastInterior },
				};
				auto YawOf = [](const FVector2D& Dir) { return FMath::RadiansToDegrees(FMath::Atan2(Dir.Y, Dir.X)); };

				/**
				 * 교실 — **칠판을 먼저** 창 없는 벽(북 → 칸막이 순) 가운데에 건다. 책상 줄이 그 벽을 본다. 벽을 돌며 우연히 걸리게 두면 칠판이 방 귀퉁이 ·
				 * 책상 줄 옆구리에 섰다.
				 */
				/**
				 * 벽 가운데에서 옆으로 0.5m씩 밀며 문 앞을 피한 자리 — 가운데만 보면 칸막이 가운데의 복도 문 · 방 사이 문에 걸려 칠판이 하나도 안 섰다
				 * (2026-12-04 견본 학교 사진 — 칠판 없는 교실).
				 */
				auto SlideFree = [&](const FWallRun& Run, double Inset, double HalfAlong, double Reach, FVector2D& OutAt)
				{
					const FVector2D Dir = (Run.To - Run.From).GetSafeNormal();
					const double Limit = FVector2D::Distance(Run.From, Run.To) * 0.5 - HalfAlong - 0.2;
					for (double Offset = 0.0; Offset <= Limit; Offset += 0.5)
					{
						for (const double Sign : { 1.0, -1.0 })
						{
							const FVector2D At = (Run.From + Run.To) * 0.5 + Dir * Offset * Sign + Run.Inward * Inset;
							if (!NearDoor(At, Reach))
							{
								OutAt = At;
								return true;
							}
						}
					}
					return false;
				};
				int32 BoardRun = INDEX_NONE;
				FVector2D BoardAt = FVector2D::ZeroVector;
				if (Plan.Center == ECenter::SchoolRows)
				{
					for (const int32 RunIndex : { 1, 2, 3, 0 })
					{
						const FWallRun& Run = Runs[RunIndex];
						FVector2D At;
						// 벽에 붙은 판이라 문 구멍(±0.7)에만 안 걸리면 된다 — 문 앞 1.4m까지 비우게 하면(1.2) 8.6m 교실 벽 어디에도 못 걸었다
						if (Run.bTallOk && SlideFree(Run, 0.1, 1.55, 1.0, At))
						{
							EmitProp(TEXT("Blackboard"), At.X, At.Y, Z0, YawOf(Run.Inward));
							const FVector2D Half = ((Run.To - Run.From).GetSafeNormal() * 1.6).GetAbs() + (Run.Inward * 1.2).GetAbs();
							Taken.Add(FBox2D(At - Half, At + Half));
							BoardRun = RunIndex;
							BoardAt = At;
							UsedOnce.Add(TEXT("Blackboard"));
							break;
						}
					}
					if (BoardRun == INDEX_NONE)
					{
						BoardRun = 1;
						BoardAt = (Runs[1].From + Runs[1].To) * 0.5;
					}
				}
				/**
				 * 예배당 — **제단을 먼저** 동쪽(문이 막으면 서쪽) 벽 가운데에. 긴 의자 줄이 그쪽을 본다.
				 */
				int32 AltarRun = INDEX_NONE;
				FVector2D AltarAt = FVector2D::ZeroVector;
				if (Plan.Center == ECenter::PewRows)
				{
					// 짧은 벽 끝에 — 긴 신랑을 따라 의자 줄이 선다. 긴 벽에 두었더니 22m 예배당에서 의자 줄이 좁은 쪽으로 다섯 줄만 섰다
					const bool bLongY = Room.Y1 - Room.Y0 > Room.X1 - Room.X0;
					const TArray<int32> Order = bLongY ? TArray<int32>{ 1, 0, 3, 2 } : TArray<int32>{ 3, 2, 1, 0 };
					for (const int32 RunIndex : Order)
					{
						const FWallRun& Run = Runs[RunIndex];
						FVector2D At;
						if (FVector2D::Distance(Run.From, Run.To) > 5.0 && SlideFree(Run, 1.05, 1.05, 1.2, At))
						{
							EmitProp(TEXT("Altar"), At.X, At.Y, Z0, YawOf(Run.Inward));
							const FVector2D Half = ((Run.To - Run.From).GetSafeNormal() * 1.4).GetAbs() + (Run.Inward * 1.4).GetAbs();
							Taken.Add(FBox2D(At - Half, At + Half));
							AltarRun = RunIndex;
							// 의자 줄은 벽 가운데 기준(제단이 조금 밀려도 통로는 방 가운데)
							AltarAt = (Run.From + Run.To) * 0.5;
							break;
						}
					}
				}

				// ---- 벽을 따라
				for (int32 RunIndex = 0; RunIndex < 4; ++RunIndex)
				{
					const FWallRun& WallRun = Runs[RunIndex];
					// 제단 · 칠판 벽에는 다른 것을 안 세운다
					if (RunIndex == AltarRun || RunIndex == BoardRun)
					{
						continue;
					}
					const TArray<FPiece>& Pool = WallRun.bTallOk && Plan.Tall.Num() > 0 ? Plan.Tall : Plan.Low;
					if (Pool.Num() == 0)
					{
						continue;
					}
					const FVector2D Dir = (WallRun.To - WallRun.From).GetSafeNormal();
					const double Length = FVector2D::Distance(WallRun.From, WallRun.To);
					const double Yaw = YawOf(WallRun.Inward);
					double Cursor = 0.35;
					int32 Pick = Random.RandRange(0, Pool.Num() - 1);
					int32 Skipped = 0;
					while (Cursor < Length - 0.35 && Skipped < Pool.Num() * 40)
					{
						const FPiece& Piece = Pool[Pick % Pool.Num()];
						if (Piece.bOnce && UsedOnce.Contains(Piece.Prop))
						{
							++Pick;
							++Skipped;
							if (Pool.Num() == 1 || Skipped % Pool.Num() == 0)
							{
								// 하나뿐인 것만 남은 벽 — 그만
								bool bAnyFree = false;
								for (const FPiece& Other : Pool)
								{
									bAnyFree = bAnyFree || !(Other.bOnce && UsedOnce.Contains(Other.Prop));
								}
								if (!bAnyFree)
								{
									break;
								}
							}
							continue;
						}
						if (Cursor + Piece.Along > Length - 0.35)
						{
							break;
						}
						const FVector2D Center = WallRun.From + Dir * (Cursor + Piece.Along * 0.5) + WallRun.Inward * (Piece.Depth * 0.5 + 0.04);
						const FVector2D HalfExtent = (Dir * Piece.Along * 0.5).GetAbs() + (WallRun.Inward * Piece.Depth * 0.5).GetAbs() + FVector2D(0.15, 0.15);
						const FBox2D Box(Center - HalfExtent, Center + HalfExtent);
						if (NearDoor(Center, FMath::Max(Piece.Along, Piece.Depth) * 0.5) || !Free(Box))
						{
							Cursor += 0.5;
							continue;
						}
						if (Piece.bScreen)
						{
							// 병상(폭 1m)은 이 칸의 한쪽에, 가림막(벽에서 방 안으로 1.8m)은 다른 쪽에 — 병상마다 칸이 나뉜다
							const FVector2D BedAt = Center - Dir * 0.2;
							EmitProp(Piece.Prop, BedAt.X, BedAt.Y, Z0, Yaw);
							const FVector2D ScreenAt = WallRun.From + Dir * (Cursor + Piece.Along - 0.05) + WallRun.Inward * 1.0;
							EmitProp(TEXT("PrivacyScreen"), ScreenAt.X, ScreenAt.Y, Z0, Yaw + 90.0);
						}
						else
						{
							EmitProp(Piece.Prop, Center.X, Center.Y, Z0, Yaw + Piece.YawAdd);
						}
						Taken.Add(Box);
						if (Piece.bOnce)
						{
							UsedOnce.Add(Piece.Prop);
						}
						if (Piece.bChair)
						{
							// 책상 앞 의자 — 벽(책상)을 본다.
							const FVector2D Seat = Center + WallRun.Inward * (Piece.Depth * 0.5 + 0.4);
							EmitProp(TEXT("Chair"), Seat.X, Seat.Y, Z0, Yaw + 180.0);
						}
						Cursor += Piece.Along + Random.FRandRange(0.4, 1.2);
						++Pick;
					}
				}

				// ---- 가운데
				auto CenterFree = [&](const FVector2D& P, double Reach)
				{
					return !NearDoor(P, Reach) && Free(FBox2D(P - FVector2D(Reach, Reach), P + FVector2D(Reach, Reach)));
				};
				auto InsideRoom = [&](const FVector2D& P, double Margin)
				{
					return P.X > Room.X0 + Margin && P.X < Room.X1 - Margin && P.Y > Room.Y0 + Margin && P.Y < Room.Y1 - Margin;
				};
				const double CX0 = Room.X0 + 2.4, CX1 = Room.X1 - 2.4, CY0 = Room.Y0 + 2.4, CY1 = Room.Y1 - 2.4;
				const bool bHasCenter = CX1 > CX0 && CY1 > CY0;
				const FVector2D Mid((Room.X0 + Room.X1) * 0.5, (Room.Y0 + Room.Y1) * 0.5);
				switch (Plan.Center)
				{
				case ECenter::Table:
				case ECenter::Desk:
				{
					if (!bHasCenter || !CenterFree(Mid, 1.6))
					{
						break;
					}
					const double TableYaw = (Random.FRand() < 0.5f) ? 0.0 : 90.0;
					if (Plan.Center == ECenter::Desk)
					{
						// 사무실 · 진료소 접수 — 책상 둘을 마주 붙이고 의자 둘
						const FVector2D Across = FVector2D(1.0, 0.0).GetRotated(TableYaw);
						EmitProp(TEXT("Desk"), Mid.X - Across.X * 0.36, Mid.Y - Across.Y * 0.36, Z0, TableYaw + 180.0);
						EmitProp(TEXT("Desk"), Mid.X + Across.X * 0.36, Mid.Y + Across.Y * 0.36, Z0, TableYaw);
						EmitProp(TEXT("Chair"), Mid.X - Across.X * 1.1, Mid.Y - Across.Y * 1.1, Z0, TableYaw);
						EmitProp(TEXT("Chair"), Mid.X + Across.X * 1.1, Mid.Y + Across.Y * 1.1, Z0, TableYaw + 180.0);
						break;
					}
					// 가운데 탁자와 의자(앉는 쪽이 탁자를 본다).
					EmitProp(TEXT("Table"), Mid.X, Mid.Y, Z0, TableYaw);
					const FVector2D Across = FVector2D(1.0, 0.0).GetRotated(TableYaw);
					const FVector2D Side = FVector2D(0.0, 1.0).GetRotated(TableYaw);
					EmitProp(TEXT("Chair"), Mid.X + Side.X * 0.75, Mid.Y + Side.Y * 0.75, Z0, TableYaw - 90.0);
					EmitProp(TEXT("Chair"), Mid.X - Side.X * 0.75, Mid.Y - Side.Y * 0.75, Z0, TableYaw + 90.0);
					if (Random.FRand() < 0.5f)
					{
						EmitProp(TEXT("Chair"), Mid.X + Across.X * 1.1, Mid.Y + Across.Y * 1.1, Z0, TableYaw + 180.0);
					}
					break;
				}
				case ECenter::MachineRows:
				case ECenter::ShelfRows:
				{
					if (!bHasCenter)
					{
						break;
					}
					// 공장 · 창고 — 가운데를 기계 · 선반 줄로(통로 2.5m). 방 싸움이 아니라 "줄 사이" 싸움이 된다(타르코프 공장).
					const bool bFactory = Plan.Center == ECenter::MachineRows;
					const TCHAR* Row = bFactory ? TEXT("Machine") : TEXT("Shelving");
					const double StepX = bFactory ? 5.0 : 3.2;
					const double StepY = bFactory ? 4.0 : 4.5;
					for (double X = CX0 + 1.3; X <= CX1 - 1.3; X += StepX)
					{
						for (double Y = CY0 + 1.0; Y <= CY1 - 1.0; Y += StepY)
						{
							if (CenterFree(FVector2D(X, Y), 1.5))
							{
								EmitProp(Row, X, Y, Z0, bFactory ? 0.0 : 90.0);
								Taken.Add(FBox2D(FVector2D(X, Y) - FVector2D(1.5, 1.5), FVector2D(X, Y) + FVector2D(1.5, 1.5)));
							}
						}
					}
					break;
				}
				case ECenter::ShopRows:
				{
					// 가게 진열대 줄 — 1.5m라 어깨 너머로 보인다. 줄 사이 1.7m, 두 개씩 잇고 1.4m 틈(가로지르는 길)
					for (double X = Room.X0 + 2.6; X <= Room.X1 - 2.6; X += 2.6)
					{
						int32 InRow = 0;
						for (double Y = Room.Y0 + 2.4; Y + 1.0 <= Room.Y1 - 1.8; )
						{
							const FVector2D P(X, Y + 1.0);
							const FBox2D Box(P - FVector2D(0.6, 1.15), P + FVector2D(0.6, 1.15));
							if (!NearDoor(P, 1.0) && Free(Box))
							{
								EmitProp(TEXT("ShopShelf"), P.X, P.Y, Z0, 0.0);
								Taken.Add(Box);
								++InRow;
							}
							Y += (InRow % 2 == 1) ? 2.0 : 3.4;
						}
					}
					break;
				}
				case ECenter::SchoolRows:
				{
					// 책상 줄 — 칠판을 보고, 칠판에서 2.4m부터 1.35m 간격, 옆으로 1m(셋마다 통로)
					const FWallRun& Board = Runs[BoardRun];
					const FVector2D Toward = -Board.Inward;
					const FVector2D Lateral(-Toward.Y, Toward.X);
					// 칠판이 문을 피해 옆으로 밀렸으면 책상 줄도 칠판을 따라간다
					const FVector2D BoardMid = BoardAt - Board.Inward * 0.1;
					const double DeskYaw = YawOf(Toward);
					for (int32 Row = 0; Row < 12; ++Row)
					{
						const FVector2D RowAt = BoardMid + Board.Inward * (2.4 + Row * 1.35);
						if (!InsideRoom(RowAt, 1.0) && Row > 0)
						{
							break;
						}
						for (int32 Col = -6; Col <= 6; ++Col)
						{
							const double Offset = Col * 1.0 + FMath::Sign(static_cast<double>(Col)) * (FMath::Abs(Col) / 3) * 0.6;
							const FVector2D P = RowAt + Lateral * Offset;
							if (InsideRoom(P, 1.0) && CenterFree(P, 0.55))
							{
								EmitProp(TEXT("SchoolDesk"), P.X, P.Y, Z0, DeskYaw);
								Taken.Add(FBox2D(P - FVector2D(0.45, 0.45), P + FVector2D(0.45, 0.45)));
							}
						}
					}
					break;
				}
				case ECenter::PewRows:
				{
					if (AltarRun == INDEX_NONE)
					{
						break;
					}
					// 긴 의자 — 제단을 보고 가운데 통로 1.4m를 두고 좌우 한 줄씩(3m), 1.1m 간격
					const FWallRun& AltarWall = Runs[AltarRun];
					const FVector2D Toward = -AltarWall.Inward;
					const FVector2D Lateral(-Toward.Y, Toward.X);
					const FVector2D AltarMid = AltarAt;
					for (int32 Row = 0; Row < 20; ++Row)
					{
						const FVector2D RowAt = AltarMid + AltarWall.Inward * (3.4 + Row * 1.1);
						if (!InsideRoom(RowAt, 1.6))
						{
							break;
						}
						for (const double Sign : { -1.0, 1.0 })
						{
							const FVector2D P = RowAt + Lateral * Sign * (0.7 + 1.5);
							const FVector2D EndA = P + Lateral * 1.55;
							const FVector2D EndB = P - Lateral * 1.55;
							const FVector2D Half = (Lateral * 1.55).GetAbs() + (Toward * 0.35).GetAbs();
							if (InsideRoom(EndA, 0.5) && InsideRoom(EndB, 0.5) && !NearDoor(P, 1.5) && Free(FBox2D(P - Half, P + Half)))
							{
								EmitProp(TEXT("Pew"), P.X, P.Y, Z0, YawOf(Toward));
								Taken.Add(FBox2D(P - Half, P + Half));
							}
						}
					}
					break;
				}
				case ECenter::HayClusters:
				{
					// 헛간 — 건초 더미를 띄엄띄엄(4m 칸에 반쯤), 사이로 걷는다
					for (double X = Room.X0 + 2.6; X <= Room.X1 - 2.6; X += 4.0)
					{
						for (double Y = Room.Y0 + 2.6; Y <= Room.Y1 - 2.6; Y += 4.0)
						{
							const FVector2D P(X + Random.FRandRange(-0.5, 0.5), Y + Random.FRandRange(-0.5, 0.5));
							if (Random.FRand() < 0.55f && CenterFree(P, 1.1))
							{
								EmitProp(TEXT("HayBale"), P.X, P.Y, Z0, Random.RandRange(0, 3) * 90.0);
								Taken.Add(FBox2D(P - FVector2D(1.1, 1.1), P + FVector2D(1.1, 1.1)));
							}
						}
					}
					break;
				}
				case ECenter::GarageBays:
				{
					// 정비소 — 가운데에 작업 섬(작업대 · 타이어 · 드럼통 · 팔레트), 5 × 4m 칸
					const TCHAR* Island[] = { TEXT("Workbench"), TEXT("Tires"), TEXT("BarrelRed"), TEXT("Pallets"), TEXT("ToolChest") };
					for (double X = CX0 + 0.5; bHasCenter && X <= CX1 - 0.5; X += 5.0)
					{
						for (double Y = CY0 + 0.5; Y <= CY1 - 0.5; Y += 4.0)
						{
							const FVector2D P(X, Y);
							if (CenterFree(P, 1.3))
							{
								EmitProp(Island[Random.RandRange(0, static_cast<int32>(UE_ARRAY_COUNT(Island)) - 1)], P.X, P.Y, Z0, Random.RandRange(0, 3) * 90.0);
								Taken.Add(FBox2D(P - FVector2D(1.3, 1.3), P + FVector2D(1.3, 1.3)));
							}
						}
					}
					break;
				}
				default:
					break;
				}
				// 1층 넓은 방이면 지게차 하나 — 통로 끝에.
				if (Plan.bForklift && bHasCenter && (CX1 - CX0) > 6.0 && CenterFree(FVector2D(CX1 - 0.5, CY0 + 0.5), 1.6))
				{
					EmitProp(TEXT("Forklift"), CX1 - 0.5, CY0 + 0.5, Z0, Random.FRandRange(0.0, 360.0));
				}

				// ---- 꾸밈(대기열 82) — 가구가 다 선 뒤 빈 벽에. 창 없는 벽만(창 자리는 가구 펼치기가 모른다 — 창을 가리면 창 싸움이 없어진다),
				// 문 옆 · 가구 앞은 피하고 벽마다 둘까지 1.6m 띄워서. 벽 면에 붙인다(원점 = 벽 면, 앞 +X가 방 안).
				if (Plan.Decor.Num() > 0)
				{
					int32 DecorPick = Random.RandRange(0, Plan.Decor.Num() - 1);
					for (int32 RunIndex = 0; RunIndex < 4; ++RunIndex)
					{
						const FWallRun& WallRun = Runs[RunIndex];
						if (!WallRun.bTallOk || RunIndex == AltarRun || RunIndex == BoardRun)
						{
							continue;
						}
						const FVector2D Dir = (WallRun.To - WallRun.From).GetSafeNormal();
						const double Length = FVector2D::Distance(WallRun.From, WallRun.To);
						int32 Placed = 0;
						double LastAt = -10.0;
						for (double At = 0.8; At < Length - 0.6 && Placed < 2; At += 0.5)
						{
							const TCHAR* Item = Plan.Decor[DecorPick % Plan.Decor.Num()];
							const double Half = DecorHalfWidth(Item);
							if (At - LastAt < 1.6 + Half || At - Half < 0.3 || At + Half > Length - 0.3)
							{
								continue;
							}
							if (UsedOnce.Contains(Item))
							{
								++DecorPick;
								continue;
							}
							const FVector2D Near = WallRun.From + Dir * At + WallRun.Inward * 0.2;
							const FVector2D HalfExtent = (Dir * Half).GetAbs() + (WallRun.Inward * 0.2).GetAbs();
							if (NearDoor(Near, Half) || !Free(FBox2D(Near - HalfExtent, Near + HalfExtent)))
							{
								continue;
							}
							const FVector2D OnWall = WallRun.From + Dir * At + WallRun.Inward * 0.01;
							EmitProp(Item, OnWall.X, OnWall.Y, Z0, YawOf(WallRun.Inward));
							Taken.Add(FBox2D(Near - HalfExtent, Near + HalfExtent));
							// 화이트보드는 방에 하나
							if (FCString::Strcmp(Item, TEXT("Whiteboard")) == 0)
							{
								UsedOnce.Add(Item);
							}
							LastAt = At;
							++Placed;
							++DecorPick;
						}
					}
				}

				// ---- 깔개 — 방 가운데(탁자 밑이면 탁자가 그 위에 선다). 긴 쪽을 방의 긴 쪽에
				if (Plan.bRug && Room.X1 - Room.X0 > 3.6 && Room.Y1 - Room.Y0 > 3.0)
				{
					EmitProp(TEXT("Rug"), Mid.X, Mid.Y, Z0, (Room.X1 - Room.X0) >= (Room.Y1 - Room.Y0) ? 0.0 : 90.0);
				}

				// 천장 면 높이(건물 바닥 기준 m) — 윗층 바닥판 밑의 천장 판(2cm), 맨 위층은 지붕 밑
				const bool bTopFloor = Floor == C.Floors - 1;
				const double Ceiling = bTopFloor ? C.Floors * C.FloorHeight - 0.025 : (Floor + 1) * C.FloorHeight - C.Slab - 0.025;
				const bool bHasCeiling = !bTopFloor || C.bRoof;

				// ---- 천장 배관(정비소 · 창고 · 공장) — 가장 긴 벽을 따라 4m 토막을 잇는다
				if (Plan.bPipes && bHasCeiling)
				{
					int32 Longest = 0;
					for (int32 RunIndex = 1; RunIndex < 4; ++RunIndex)
					{
						if (FVector2D::Distance(Runs[RunIndex].From, Runs[RunIndex].To) > FVector2D::Distance(Runs[Longest].From, Runs[Longest].To))
						{
							Longest = RunIndex;
						}
					}
					const FWallRun& PipeWall = Runs[Longest];
					const FVector2D Dir = (PipeWall.To - PipeWall.From).GetSafeNormal();
					const double Length = FVector2D::Distance(PipeWall.From, PipeWall.To);
					const int32 Pieces = FMath::FloorToInt((Length - 0.4) / 4.0);
					for (int32 Piece = 0; Piece < Pieces; ++Piece)
					{
						const FVector2D At = (PipeWall.From + PipeWall.To) * 0.5 + Dir * ((Piece - (Pieces - 1) * 0.5) * 4.0) + PipeWall.Inward * 0.02;
						EmitProp(TEXT("PipeRun"), At.X, At.Y, Ceiling, YawOf(PipeWall.Inward));
					}
				}

				// ---- 천장 등 — 고른 칸격자, **빛은 방 가운데에 가장 가까운 하나만**(`Light=1`). 나머지는 빛나는 메쉬뿐 — 방마다 점광 여럿이면 마을 하나에
				// 수백 개가 되어 대규모 전투에서 프레임을 먹는다(그림자 없는 점광도 화면에 걸리는 픽셀마다 계산된다)
				if (Plan.Lamp && bHasCeiling)
				{
					const FString LampName(Plan.Lamp);
					const double Spacing = LampName == TEXT("LampTube") ? 3.6 : LampName == TEXT("LampShop") ? 5.0 : 4.5;
					const double W = Room.X1 - Room.X0;
					const double D = Room.Y1 - Room.Y0;
					const int32 NX = FMath::Max(1, FMath::RoundToInt(W / Spacing));
					const int32 NY = FMath::Max(1, FMath::RoundToInt(D / Spacing));
					// 형광등은 긴 쪽이 방의 긴 쪽(메쉬 길이가 Y)
					const double LampYaw = W >= D ? 90.0 : 0.0;
					int32 Best = INDEX_NONE;
					double BestDist = TNumericLimits<double>::Max();
					const int32 First = Out.Num();
					for (int32 IX = 0; IX < NX; ++IX)
					{
						for (int32 IY = 0; IY < NY; ++IY)
						{
							const FVector2D P(Room.X0 + W * (IX + 0.5) / NX, Room.Y0 + D * (IY + 0.5) / NY);
							EmitProp(Plan.Lamp, P.X, P.Y, Ceiling, LampYaw);
							const double Dist = FVector2D::Distance(P, Mid);
							if (Dist < BestDist)
							{
								BestDist = Dist;
								Best = Out.Num() - 1;
							}
						}
					}
					if (C.bLights && Best != INDEX_NONE && Best >= First)
					{
						// 반경 = 방 대각선 반 + 1m(4 ~ 14m) — 더 크면 그림자 없는 빛이 벽 너머 바깥 땅 · 옆 방까지 밝힌다
						const double Radius = FMath::Clamp(FVector2D(W, D).Size() * 0.5 + 1.0, 4.0, 14.0);
						Out[Best].Props.Add(TEXT("Light"), TEXT("1"));
						Out[Best].Props.Add(TEXT("LightRadius"), FString::SanitizeFloat(Radius));
					}
				}
			}
		}
	}
}
