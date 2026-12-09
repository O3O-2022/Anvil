// Level Builder

#pragma once

#include "CoreMinimal.h"

/**
 * **레벨 스펙 — 글자로 적은 맵.** 파일 하나(`Config/Levels/<이름>.lvl`)가 원본이고, 에디터 블록아웃 · 런타임 맵 · 검사가
 * 전부 여기서 나온다. 위젯 빌더의 `.layout`과 같은 생각이다: 원본이 글자라 **다시 만들 수 있고, 커밋 · 리뷰가 되고, AI가 쓸 수 있다.**
 *
 * 단위는 **미터**, 원점은 맵 가운데, 한 줄이 물건 하나. `#` 뒤는 주석.
 *
 * ```
 * Level Arena size(72,40) mirror=x walls(5)
 * Base team=0 at(-30,0) radius(3.5)
 * Objective A at(-15,0) radius(8)
 * Cover low at(-15,-9) size(0.6,3)
 * Cover high at(-8,12) size(1.5,1.5)
 * Block at(0,0) size(4,8,2.5)
 * Wall at(0,10) size(20,0.4,4) rot(30)
 * Platform at(10,5) size(6,6) z(3)
 * Actor Crate at(4,4) bSomething=true
 * Building at(20,0) size(12,9) floors(3) door=sw mat=Rock     # 층 · 계단 · 창 · 칸막이 · 지붕까지 펼친다
 * Tower at(-20,10) size(10,10) floors(8)                      # 고층 — Building과 같고 층 기본값만 8
 * Mounted at(20,-3) rot(90) floor(2)                          # 거치형 무기(설정 Kinds의 Mounted) — 2층 바닥에
 * Block at(0,0) size(4,4,2) mat=Metal                         # 그리드 머티리얼(설정 Materials의 이름)
 * ```
 *
 * `mirror=x`면 한쪽만 적어도 반대쪽이 선다(본진 팀도 뒤집힌다) — **대칭이 구조로 보장된다.** 가운데(대칭축 위)에 놓인 것은
 * 하나만 선다. 자세한 문법은 `Docs/도구/레벨빌더.md`.
 */

/** 스펙에 적는 물건의 종류. */
enum class ELBShapeKind : uint8
{
	/** 걸을 수 없는 벽 · 덩어리. */
	Wall,
	Block,
	/** 엄폐 — 낮은(앉으면 숨는다) · 높은(서서도 숨는다). */
	CoverLow,
	CoverHigh,
	/** 떠 있는 판(`z()` 높이). 검사는 머리 위로 친다. */
	Platform,
	/** 게임 액터 — 설정(`Kinds`)의 클래스로 선다. `Base` · `Objective`도 여기다(이름만 약속). */
	Actor,
	/**
	 * **소품**(`Prop Sandbags at() rot() scale()`) — 설정 `Props`의 메쉬. 이름이 `ActorKind`, 배율이 `Size`. 검사(`LB.Check`)는 안 본다 —
	 * 모양 검사는 블록아웃이 맡고 소품은 보이는 것이다.
	 */
	Prop,
	/**
	 * **장식 상자**(건물이 펼칠 때 저절로) — 창틀 · 창턱 · 층 띠 · 처마 · 실외기. 부딪히지 않고(`NoCollision`) 검사 · 내비가 안 본다 —
	 * 모양은 보이는 것이고 싸움의 모양은 벽이 정한다. 5cm짜리 창턱이 걸음을 막거나 저격 자리를 바꾸면 안 된다.
	 */
	Trim,
	/**
	 * **숲 구역**(`Forest at() size(가로,세로) rot() density=140 gaps=0.25 props=TreePine,Birch`) — 그 네모 안에 나무 · 덤불 · 쓰러진 통나무를
	 * 빽빽하게 흩는다. 그 자체는 아무것도 막지 않고(검사 · 지형 누르기 · 내비가 안 본다) 흩어진 소품이 막는다. `gaps`만큼은 잡음으로 빈터를
	 * 남긴다 — 고르게 흩으면 숲이 아니라 과수원이다.
	 */
	Forest,
	/**
	 * **내비 구역**(`NavZone at() size(가로,세로) rot()`) — 내비메시를 맵 전체가 아니라 여기에만 깐다. 스펙에 하나라도 있으면 맵 전체 경계를
	 * 안 세운다. 수 km 맵에서 전체에 깔면 판 중 생성이 몇 분 · 메모리 수백 MB라(1km 골짜기의 수십 배) 마을 · 거점 · 길에만 깐다. 아무것도 막지 않는다.
	 */
	NavZone,
	/**
	 * **비워 둘 칸**(건물이 펼칠 때 저절로 — 스펙에는 안 적는다) — 문 앞뒤(`ActorKind` = `Door`) · 계단 복도(`Stair`, 맨 아래부터 맨 위 층까지).
	 * 아무것도 세우지 않고 막지도 않는다. 벽 밑 잡동사니 · 빈 땅 흩기가 여기를 피하고(계단 위 드럼통에 막혀 못 올라갔다), `LB.Check`가 여기에 걸린
	 * 소품 · 벽을 "문 앞 막힘" · "계단 막힘"으로 알린다. `Line`이 그 건물의 줄이라 건물 제 조각과 남의 것을 가른다.
	 */
	Clear,
	/**
	 * **산맥 구역**(`Mountains at() size(가로,세로,높이) rot()`) — 그 네모(귀퉁이를 둥글린 · 가장자리를 잡음으로 흔든) 안에 능선 잡음
	 * (`Terrain ridgescale()`)으로 산을 올린다. 맵 전체에 산 잡음을 깔면 전선이 될 들판까지 산이 된다 — 산이 설 곳을 스펙이 정한다(32km 맵,
	 * 2026-11-02). 게임 모양(길 · 마을) 둘레 `ridgeclear` m 안에서는 산이 낮아진다 — 길이 지나는 곳이 저절로 고개가 된다. 아무것도 막지 않는다.
	 */
	Mountains,
	/**
	 * **섬**(`Island at() size(가로,세로) h(솟은 높이) rot() shore=40`) — 판 곳(`dig`, 바다) 안에 땅을 다시 올린다. `size`는 마른 땅(타원)이고
	 * 기슭은 그 바깥 `shore` m에 걸쳐 바다 바닥에서 물 위 `h` m까지 완만하게 오른다(상륙정이 대고 병사가 걸어 올라가게). 가장자리는 잡음으로 흔든다. 바다는 네모(`dig`)뿐이라 섬을 만들
	 * 길이 없었다 — 네모 바다를 여럿 이어 붙이면 섬이 네모가 된다(대기열 921). 아무것도 막지 않고, 섬 위에는 흩기(나무 · 덤불)가 다시 선다.
	 */
	Island,
	/**
	 * **땅 재질 패치**(`Patch at() size(가로,세로) rot() mat=Dirt edge=6`, 대기열 947) — 밭 · 흙 · 마른 풀 · 바퀴 자국. 판에서는 아무것도 안 한다:
	 * 랜드스케이프를 구울 때(`cb_make_landscape.py`, 다시 굽지 않고 칠만 `--paint`) 그 칠 층을 칠한다 — 그리기 비용 0. 땅을 안 누르고
	 * 막지도 않는다(상자 판으로 깔면 둘레 땅이 눌려 언덕마다 평평한 마당이 생긴다).
	 */
	Patch,
};

/** 물건 하나. 길이는 전부 미터, 각은 도. */
struct LEVELBUILDER_API FLBShape
{
	ELBShapeKind Kind = ELBShapeKind::Block;
	/** 게임 액터의 종류 이름 — `Base` · `Objective` · 설정에 적은 아무 이름. */
	FName ActorKind;
	/** 거점 이름 같은 표시 이름(없으면 빈칸). */
	FString Name;
	FVector2D Center = FVector2D::ZeroVector;
	/** 가로 · 세로 · 높이. */
	FVector Size = FVector(1.0, 1.0, 1.0);
	/** 바닥에서 얼마나 떠 있나. */
	double Z = 0.0;
	double Yaw = 0.0;
	/**
	 * **기울기**(도, 장식 `Trim`만 — 대기열 91). 경사 지붕 · 차양 · 아치 지붕 조각. 충돌 상자(벽 · 덩어리 · 판)는 늘 0 — 검사(`LB.Check`) ·
	 * 내비 · 문 자리 셈이 전부 "Yaw만 도는 상자"를 가정한다. 거울(x · y)이면 Roll이 뒤집힌다(`MirrorOf`).
	 */
	double Pitch = 0.0;
	double Roll = 0.0;
	bool bHasYaw = false;
	int32 Team = INDEX_NONE;
	double Radius = 0.0;
	/**
	 * **땅을 판다**(m, `dig(4)`) — 지형 안에서 이 모양의 네모(게임 액터는 `Width` · `Length`, 그 밖은 `size`)를 이만큼 판 우묵한 곳. 가장자리는
	 * 기슭(깊이 × 5m, 4~25m)에 걸쳐 매끄럽게 — 걸어 들어간다. 게임 액터는 판 바닥(가운데 땅 높이)에 앉는다: 깊은 물 `Actor Water … Depth=4 dig(4)`의
	 * 수면이 둘레 땅 높이가 된다. 지형(`Terrain`)이 있어야 판다(언덕 없이 `height(0)`도 된다).
	 */
	double Dig = 0.0;
	/** 대칭에서 뺀다. */
	bool bNoMirror = false;
	/**
	 * **땅을 따라 앉는다**(`ground`, 대기열 947) — 둘레 땅을 높이 0으로 누르지 않고, 상자를 제 가운데 땅 높이만큼 올린다. 들판의 산울타리 ·
	 * 돌담 · 엄폐처럼 언덕 위에 놓일 짧은 모양에. 안 쓰면 모양 둘레 `clear` m가 0으로 눌려 언덕 위에서 지름 백 m 웅덩이가 팼다. 긴 모양은
	 * 비탈에서 한쪽이 뜨므로 10 ~ 20m 토막으로 적는다. 건물에는 쓰지 않는다(조각마다 높이가 달라 벽이 어긋난다).
	 */
	bool bGround = false;
	/** 그림 없이 충돌만(보이지 않는 경계 벽 — `Level … bounds=open`). */
	bool bInvisible = false;
	/**
	 * **높이를 땅에서 안 잰다**(`absz` — 게임 액터만). 보통 액터는 제 가운데 땅 높이 + `z`에 서는데, 맵 전체를 덮는 물(게임 안 편집기의 수위)은
	 * 가운데 땅이 언덕이든 골이든 같은 높이여야 한다 — `z`가 곧 월드 높이(m).
	 */
	bool bAbsoluteZ = false;
	FString MirrorName;
	int32 MirrorTeam = INDEX_NONE;
	/** 그리드 머티리얼 이름(`mat=Metal` — 설정의 `Materials`). 비우면 그 층의 기본값. */
	FName Material;
	/** 그 밖의 `이름=값` — 게임 액터의 속성에 그대로 넣는다. */
	TMap<FString, FString> Props;
	/** 스펙의 몇째 줄(오류 · 검사 보고용). 대칭으로 생긴 것은 원본 줄. */
	int32 Line = 0;
	bool bMirrored = false;

	bool IsGeometry() const
	{
		return Kind != ELBShapeKind::Actor && Kind != ELBShapeKind::Prop && Kind != ELBShapeKind::Trim && Kind != ELBShapeKind::Forest
			&& Kind != ELBShapeKind::NavZone && Kind != ELBShapeKind::Clear && Kind != ELBShapeKind::Mountains && Kind != ELBShapeKind::Island
			&& Kind != ELBShapeKind::Patch;
	}
	/** 윗면 높이(미터). */
	double Top() const { return Z + Size.Z; }
};

/** 레벨 한 장. */
struct LEVELBUILDER_API FLBLevelSpec
{
	FString Name;
	/** 바닥 크기(미터). */
	FVector2D Size = FVector2D(60.0, 40.0);
	/** 울타리 높이 · 두께. 0이면 울타리 없음. */
	double WallHeight = 0.0;
	double WallThickness = 0.4;
	/**
	 * **열린 가장자리**(`Level … bounds=open`, 대기열 935) — 울타리는 충돌만 남기고 그리지 않는다(보이지 않는 경계). 큰 갈색 담이 수평선에 서서
	 * "프로토타입" 같았고 상점 사진이 여러 장 탈락했다. 울타리 밑 가로등 · 기둥도 안 세운다. 바깥 땅도 같이 선다(`outskirts`).
	 */
	bool bOpenBounds = false;
	/**
	 * 바깥 땅 폭 · 가장 높은 산 높이(m, `outskirts(3000,250)`) — 맵 밖에 땅을 둘러 가장자리에서 낮게 이어지다 멀리서 산으로 솟는다(대기열 935 · 947 ⑤).
	 * 0, 0(`outskirts(0)`)이면 맵 크기로 정한다(폭 = 긴 변의 0.6배, 1.2 ~ 6km · 높이 = 폭의 8%). 적기만 하면 울타리는 그대로 보인다 —
	 * 숨기는 것은 `bounds=open`(935가 켠다). 안 적으면(-1) 바깥 땅 없음.
	 */
	double OutskirtWidth = -1.0;
	double OutskirtHeight = 0.0;
	/** 바깥 땅 재질(`outskirtmat=Grass`) — 비우면 지형 · 바닥 재질(아스팔트 · 콘크리트 · 나무 바닥 맵은 풀). */
	FName OutskirtMaterial;
	bool bFloor = true;
	/** 바닥 머티리얼 이름(`Level … floor=Grass`). 비우면 설정의 바닥 기본값. */
	FName FloorMaterial;
	/** `x` · `y` · `point` · 빈칸. */
	FString Mirror;
	/** 저절로 꾸미기(엄폐 → 모래주머니 · 벽 밑 잡동사니 · 나무) — `Level … dress=off`로 끈다(훈련장처럼 길이 정확해야 하는 맵). */
	bool bDress = true;

	/**
	 * **빈 땅 흩기 배율**(`Level … scatter=0.1`) — `GroundSets`의 헥타르당 수에 곱한다. 8km 맵(6400ha)에서 25그루/ha면 16만 그루라, 넓은 맵은
	 * 들판을 성기게 두고 숲은 `Forest` 구역으로 모은다.
	 */
	double ScatterScale = 1.0;

	/**
	 * **길에도 내비**(`Level … navroads=on`) — 흙 · 아스팔트 판(높이 0.2m 밑)마다 양옆 15m를 내비 구역으로. `NavZone`만 두면 마을끼리 이어지지
	 * 않아 AI가 마을 밖으로 못 나간다 — 길이 마을을 잇는다(보병은 길을 따라, 탈것도 길로).
	 */
	bool bNavRoads = false;

	/**
	 * **거리**(`Level … streets=on`, 대기열 90) — 포장길(`Platform … mat=Asphalt` 얇은 판)마다 인도 · 연석 · 횡단보도 · 신호등 · 가로등 · 표지 · 세운 차 ·
	 * 정류장을 붙인다(`LevelBuilderStreets.cpp`). 길 줄의 `class=main|local|alley|none` · `sidewalk=` · `parking=` · `lights=off`가 덮는다. 기본은 꺼짐 — 맵마다 켠다.
	 */
	bool bStreets = false;

	/**
	 * **지형**(`Terrain height(14) scale(120) seed(3) cell(5) clear(18) edge(30) mat=Grass`) — 평평한 바닥 대신 언덕 · 골짜기. 본진 ·
	 * 거점 · 건물 · 물건 · 탈것 자리 둘레(`clear` m)와 맵 가장자리(`edge` m)는 평평하게 누른다 — 건물이 언덕에 박히거나 뜨지 않게, 울타리
	 * 벽이 땅에 묻히지 않게. 대칭 맵이면 지형도 대칭(공정성). 없으면 예전처럼 평평한 판.
	 */
	bool bTerrain = false;
	double TerrainHeight = 12.0;
	double TerrainScale = 120.0;
	int32 TerrainSeed = 1;
	double TerrainCell = 5.0;
	double TerrainClear = 18.0;
	double TerrainEdge = 30.0;
	/**
	 * **산맥**(`Terrain … ridgescale(2400) ridgeclear(700)`) — `Mountains` 구역 안의 능선 크기(m)와 게임 모양에서 산이 다 솟기까지의 거리(m).
	 * 언덕의 `clear`(수십 m)를 산에 쓰면 길가가 수백 m 절벽이 된다 — 산은 그만큼 먼 데서부터 낮아져야 비탈이 탈것이 오를 만하다.
	 */
	double TerrainRidgeScale = 2400.0;
	double TerrainRidgeClear = 700.0;
	FName TerrainMaterial;
	/**
	 * **덧칠 파일**(`Terrain … overlay=<이름> paintmats=Grass,Dirt,…`) — 게임 안 편집기가 내보낸 `.lvl` 옆 `<이름>.height.png`(16비트, 32768 = 0, 1 = 1 cm) ·
	 * `<이름>.paint.png`(8비트 칠 번호, k = `paintmats`의 k번째). 붓으로 깎은 땅을 글자 줄로 들면 스펙이 수 MB가 되어 그림 둘로 따로 든다.
	 */
	FString TerrainOverlayFile;
	TArray<FName> TerrainOverlayMaterials;
	/** 대칭 · 울타리까지 펼친 물건 전부. */
	TArray<FLBShape> Shapes;

	int32 CountActors(FName Kind) const;
};

/** 글자 → 레벨. 오류는 `N째 줄: …`로 모은다 — 한 줄이 틀려도 나머지는 선다. */
struct LEVELBUILDER_API FLevelBuilderParser
{
	static bool Parse(const FString& Text, FLBLevelSpec& Out, TArray<FString>& OutErrors);
};
