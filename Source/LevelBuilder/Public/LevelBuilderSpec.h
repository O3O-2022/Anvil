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
	bool bHasYaw = false;
	int32 Team = INDEX_NONE;
	double Radius = 0.0;
	/** 대칭에서 뺀다. */
	bool bNoMirror = false;
	FString MirrorName;
	int32 MirrorTeam = INDEX_NONE;
	/** 그리드 머티리얼 이름(`mat=Metal` — 설정의 `Materials`). 비우면 그 층의 기본값. */
	FName Material;
	/** 그 밖의 `이름=값` — 게임 액터의 속성에 그대로 넣는다. */
	TMap<FString, FString> Props;
	/** 스펙의 몇째 줄(오류 · 검사 보고용). 대칭으로 생긴 것은 원본 줄. */
	int32 Line = 0;
	bool bMirrored = false;

	bool IsGeometry() const { return Kind != ELBShapeKind::Actor; }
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
	bool bFloor = true;
	/** 바닥 머티리얼 이름(`Level … floor=Grass`). 비우면 설정의 바닥 기본값. */
	FName FloorMaterial;
	/** `x` · `y` · `point` · 빈칸. */
	FString Mirror;
	/** 대칭 · 울타리까지 펼친 물건 전부. */
	TArray<FLBShape> Shapes;

	int32 CountActors(FName Kind) const;
};

/** 글자 → 레벨. 오류는 `N째 줄: …`로 모은다 — 한 줄이 틀려도 나머지는 선다. */
struct LEVELBUILDER_API FLevelBuilderParser
{
	static bool Parse(const FString& Text, FLBLevelSpec& Out, TArray<FString>& OutErrors);
};
