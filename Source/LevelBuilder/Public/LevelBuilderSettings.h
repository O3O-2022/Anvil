// Level Builder

#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "LevelBuilderSettings.generated.h"

class AActor;
class UMaterialInterface;
class UStaticMesh;

/**
 * **스펙의 게임 액터 종류 → 이 프로젝트의 클래스.** 플러그인은 게임을 모른다 — `Base`가 무엇인지는 여기서 알려 준다.
 *
 * 예(CombatBox): `Base` → `CBTeamSpawn`(팀 = `TeamIndex`, 반경 = `SpawnRadius`), `Objective` → `CBCapturePoint`(이름 = `DisplayName`,
 * 반경 = `CaptureArea` 구 부품).
 */
USTRUCT(BlueprintType)
struct LEVELBUILDER_API FLBKindMapping
{
	GENERATED_BODY()

	/** 스펙에 적는 이름(`Base` · `Objective` · `Actor <이름>`). */
	UPROPERTY(Config, EditAnywhere, Category = "Level Builder")
	FName Kind;

	UPROPERTY(Config, EditAnywhere, Category = "Level Builder")
	TSoftClassPtr<AActor> ActorClass;

	/**
	 * `ActorClass`를 못 읽을 때(그 블루프린트가 없는 기계 · 아직 안 만든 에셋) 대신 세울 클래스. 블루프린트 에셋은 저장소 밖에서
	 * 따로 오갈 수 있어서, C++ 부모를 적어 두면 에셋이 없어도 맵이 선다.
	 */
	UPROPERTY(Config, EditAnywhere, Category = "Level Builder")
	TSoftClassPtr<AActor> FallbackClass;

	/** 팀 번호를 넣을 정수 속성(없으면 비움). */
	UPROPERTY(Config, EditAnywhere, Category = "Level Builder")
	FName TeamProperty;

	/** 이름을 넣을 속성(FText · FString · FName). */
	UPROPERTY(Config, EditAnywhere, Category = "Level Builder")
	FName NameProperty;

	/**
	 * 반경을 넣을 곳 — 실수 속성이면 cm로, **구(Sphere) 부품을 가리키는 속성**이면 그 구의 반경으로. 거점처럼 반경이 부품에
	 * 사는 액터가 있어서 둘 다 받는다.
	 */
	UPROPERTY(Config, EditAnywhere, Category = "Level Builder")
	FName RadiusProperty;

	/** 바닥에서 띄울 높이(cm). 캡슐로 서는 액터는 반 높이만큼 띄워야 바닥에 안 박힌다. */
	UPROPERTY(Config, EditAnywhere, Category = "Level Builder")
	float ZOffset = 0.f;
};

/** 프로젝트 설정 → Plugins → Level Builder. */
/** 스펙에서 부르는 머티리얼 이름(`mat=Metal`) → 머티리얼. */
USTRUCT(BlueprintType)
struct LEVELBUILDER_API FLBMaterialAlias
{
	GENERATED_BODY()

	UPROPERTY(Config, EditAnywhere, Category = "Level Builder")
	FName Name;

	UPROPERTY(Config, EditAnywhere, Category = "Level Builder")
	TSoftObjectPtr<UMaterialInterface> Material;

	/**
	 * **맞았을 때 무엇이 튀나** — 물리 재질(표면 종류). 게임은 맞은 면의 물리 재질로 탄착 효과(쇳조각 · 유리 · 흙 · 나무 가루)를 고른다 — 이것을 안 넣으면
	 * 세운 벽 · 바닥이 다 기본 표면이라 무엇을 쏴도 같은 먼지만 났다(사용자 2026-10-03 "레벨 디자인 · 비히클에 피직스 머티리얼도 적용해야 효과가 나온다").
	 */
	UPROPERTY(Config, EditAnywhere, Category = "Level Builder")
	TSoftObjectPtr<class UPhysicalMaterial> PhysicalMaterial;
};

/** 스펙에서 부르는 소품 이름(`Prop Sandbags` · 꾸미기 규칙) → 메쉬. 메쉬의 원점은 **바닥 가운데**여야 땅에 바로 선다. */
USTRUCT(BlueprintType)
struct LEVELBUILDER_API FLBPropMapping
{
	GENERATED_BODY()

	UPROPERTY(Config, EditAnywhere, Category = "Level Builder")
	FName Name;

	UPROPERTY(Config, EditAnywhere, Category = "Level Builder")
	TSoftObjectPtr<UStaticMesh> Mesh;

	/** 끄면 부딪히지 않는다(덤불 · 낮은 잔해 · 쓰레기 — 발에 걸리면 걷기가 답답하다). */
	UPROPERTY(Config, EditAnywhere, Category = "Level Builder")
	bool bCollision = true;

	UPROPERTY(Config, EditAnywhere, Category = "Level Builder")
	bool bCastShadow = true;
	/**
	 * 끄면 부딪혀도 내비메시를 안 판다 — 가는 기둥(신호등 · 가로등 · 표지판, 대기열 90). 길가 기둥마다 내비에 작은 구멍이 나면 인도 내비가 조각나고
	 * 동적 내비 타일이 그만큼 무거워진다. 사람은 기둥에 부딪혀 비켜 간다(AI 길은 기둥 하나 폭만큼 어긋날 뿐).
	 */
	UPROPERTY(Config, EditAnywhere, Category = "Level Builder")
	bool bAffectNavigation = true;

	/** 이 거리(cm) 밖에서는 안 그린다. 0이면 늘. 작은 소품은 멀리서 안 보이니 그리지 않는다(저사양). */
	UPROPERTY(Config, EditAnywhere, Category = "Level Builder")
	float CullDistance = 0.f;

	/**
	 * **천장 등의 빛**(루멘, 대기열 82 — 사용자 "건물내부 디테일이나 라이트"). 0이 아니면 가구 펼치기가 방마다 하나 고른 등(`Light=1`)에 그림자 없는 점광을
	 * 단다. 등 메쉬 자체는 빛나는 재질이라 빛이 없어도 켜진 등으로 보인다 — 빛은 방 하나에 하나뿐(대규모 전투에서 수백 개가 되지 않게), 끄는 것은 `lb.InteriorLights 0`.
	 */
	UPROPERTY(Config, EditAnywhere, Category = "Level Builder")
	float LightLumens = 0.f;

	UPROPERTY(Config, EditAnywhere, Category = "Level Builder")
	FLinearColor LightColor = FLinearColor(1.f, 0.85f, 0.7f);

	/** 빛 자리 — 메쉬 원점(천장 면)에서 위아래(cm). 갓 밑에 두어야 천장이 갓 그림자 없이 고르게 밝다. */
	UPROPERTY(Config, EditAnywhere, Category = "Level Builder")
	float LightOffsetZ = -30.f;
};

/**
 * **엄폐를 무엇으로 덮나** — 스펙의 엄폐 머티리얼이 곧 뜻이다(Farmland의 `Cover high mat=Wood`는 산울타리 · 과수원, `Cover low mat=Rock`은
 * 돌담). 같은 머티리얼 · 높이의 첫 줄이 이긴다. `Material`이 비었으면(`None`) 머티리얼을 안 적은 엄폐.
 */
USTRUCT(BlueprintType)
struct LEVELBUILDER_API FLBCoverStyle
{
	GENERATED_BODY()

	UPROPERTY(Config, EditAnywhere, Category = "Level Builder")
	FName Material;

	/** 높은 엄폐(`Cover high`)용인가. */
	UPROPERTY(Config, EditAnywhere, Category = "Level Builder")
	bool bHigh = false;

	UPROPERTY(Config, EditAnywhere, Category = "Level Builder")
	FName Prop;

	/** `Tile` = 긴 쪽으로 이어 붙임(모래주머니 · 울타리 · 돌담 · 산울타리), `Grid` = 소품 크기 칸으로 가로 · 세로 · 높이를 채움(방벽). */
	UPROPERTY(Config, EditAnywhere, Category = "Level Builder")
	FName Fit = TEXT("Tile");

	/** 네모난 작은 엄폐(한 변 1.6m 이하)면 이것 하나(과수원의 나무). 비우면 `Prop`대로. */
	UPROPERTY(Config, EditAnywhere, Category = "Level Builder")
	FName SquareProp;
};

/** 바닥 종류마다 빈 땅에 흩을 것(풀밭 = 나무 · 덤불, 모래 = 바위 · 드문 덤불). */
USTRUCT(BlueprintType)
struct LEVELBUILDER_API FLBGroundSet
{
	GENERATED_BODY()

	/** 스펙의 `Level … floor=` 이름. */
	UPROPERTY(Config, EditAnywhere, Category = "Level Builder")
	FName Floor;

	/** 고를 소품(여러 번 적으면 그만큼 자주). */
	UPROPERTY(Config, EditAnywhere, Category = "Level Builder")
	TArray<FName> Props;

	UPROPERTY(Config, EditAnywhere, Category = "Level Builder", meta = (ClampMin = "0.0"))
	float PerHectare = 20.f;
};

/** 서 있는 면(벽 · 덩어리 · 엄폐)에서만 다른 재질로(`Sand` 벽 → 흙벽돌). 바닥 그림을 벽에 깔면 모래 물결이 벽에 섰다. */
USTRUCT(BlueprintType)
struct LEVELBUILDER_API FLBMaterialSwap
{
	GENERATED_BODY()

	UPROPERTY(Config, EditAnywhere, Category = "Level Builder")
	FName From;

	UPROPERTY(Config, EditAnywhere, Category = "Level Builder")
	FName To;
};

UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "Level Builder"))
class LEVELBUILDER_API ULevelBuilderSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	ULevelBuilderSettings();

	virtual FName GetCategoryName() const override { return TEXT("Plugins"); }

	/** 스펙 파일 폴더(프로젝트 기준). `<이름>.lvl`. */
	UPROPERTY(Config, EditAnywhere, Category = "Files")
	FString SpecDirectory = TEXT("Config/Levels");

	/** 검사 결과(보고서 · 그림)를 둘 폴더(프로젝트 기준). */
	UPROPERTY(Config, EditAnywhere, Category = "Files")
	FString ReportDirectory = TEXT("Saved/LevelBuilder");

	UPROPERTY(Config, EditAnywhere, Category = "Actors")
	TArray<FLBKindMapping> Kinds;

	/** 블록아웃 메쉬 — 한 변 100cm, 가운데가 원점인 상자. */
	UPROPERTY(Config, EditAnywhere, Category = "Blockout")
	TSoftObjectPtr<UStaticMesh> BlockMesh;

	UPROPERTY(Config, EditAnywhere, Category = "Blockout")
	TSoftObjectPtr<UMaterialInterface> BlockMaterial;

	/**
	 * **머티리얼 이름표**(`mat=Metal` · `floor=Grass`). 블록아웃 그리드 머티리얼을 이름으로 부른다 — 스펙에 에셋 경로를 적으면
	 * 길고, 경로가 바뀔 때 스펙을 다 고쳐야 한다.
	 */
	UPROPERTY(Config, EditAnywhere, Category = "Blockout")
	TArray<FLBMaterialAlias> Materials;

	/**
	 * 층마다 기본 머티리얼 이름(바닥 · 벽 · 덩어리 · 낮은 엄폐 · 높은 엄폐 · 판 순). 비었거나 이름표에 없으면 `BlockMaterial`에
	 * 층 회색을 넣는다(예전 모양).
	 */
	UPROPERTY(Config, EditAnywhere, Category = "Blockout")
	TArray<FName> LayerMaterials;

	/** 서 있는 면에서만 바꿔 쓰는 이름(바닥 · 판은 그대로). */
	UPROPERTY(Config, EditAnywhere, Category = "Blockout")
	TArray<FLBMaterialSwap> VerticalMaterials;

	FName VerticalMaterial(FName Name) const
	{
		const FLBMaterialSwap* Swap = VerticalMaterials.FindByPredicate([Name](const FLBMaterialSwap& S) { return S.From == Name; });
		return Swap ? Swap->To : Name;
	}

	/** 이름표에서 찾는다. 없으면 nullptr. */
	UMaterialInterface* FindMaterial(FName Name) const;
	/** 이름표의 물리 재질. 없으면 nullptr(엔진 기본 표면). */
	class UPhysicalMaterial* FindPhysicalMaterial(FName Name) const;

	// ---------------------------------------------------------------- 소품 · 꾸미기

	/** 소품 이름표(`Prop <이름>` · 아래 꾸미기 규칙이 부르는 이름). */
	UPROPERTY(Config, EditAnywhere, Category = "Props")
	TArray<FLBPropMapping> Props;

	const FLBPropMapping* FindProp(FName Name) const;

	/**
	 * **저절로 꾸미기** — 블록아웃 위에 소품을 얹어 맵이 "시험장"이 아니라 "장소"로 보이게. 스펙은 안 고친다(맵 열두 개가 한 번에 바뀐다).
	 * 대칭 맵은 한쪽에서 뽑아 반대쪽에 거울로 놓는다 — 부딪히는 소품은 엄폐가 되므로 양 팀이 같아야 한다. 판마다 같은 자리(씨앗 고정).
	 * 스펙에서 끄려면 `Level … dress=off`.
	 */
	UPROPERTY(Config, EditAnywhere, Category = "Dressing")
	bool bDress = true;

	/** 엄폐 덮기 규칙(머티리얼 · 높이 → 소품). 맞는 규칙이 없는 엄폐는 상자 그대로. */
	UPROPERTY(Config, EditAnywhere, Category = "Dressing")
	TArray<FLBCoverStyle> CoverStyles;

	const FLBCoverStyle* FindCoverStyle(FName Material, bool bHigh) const;

	/** 벽 밑 잡동사니(드럼통 · 상자 · 타이어 …). 벽 길이 `ClutterEveryMeters`마다 `ClutterChance`로 하나. 문 · 계단 · 다른 것과 겹치면 안 놓는다. */
	UPROPERTY(Config, EditAnywhere, Category = "Dressing")
	TArray<FName> ClutterProps;

	UPROPERTY(Config, EditAnywhere, Category = "Dressing", meta = (ClampMin = "2.0"))
	float ClutterEveryMeters = 7.f;

	UPROPERTY(Config, EditAnywhere, Category = "Dressing", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float ClutterChance = 0.55f;

	/** 울타리 안쪽을 따라 `PerimeterEveryMeters`마다(전봇대 · 가로등을 번갈아). */
	UPROPERTY(Config, EditAnywhere, Category = "Dressing")
	TArray<FName> PerimeterProps;

	UPROPERTY(Config, EditAnywhere, Category = "Dressing", meta = (ClampMin = "5.0"))
	float PerimeterEveryMeters = 25.f;

	/** 바닥(`Level … floor=`)마다 빈 땅에 흩을 것. 없는 바닥(아스팔트 · 금속)은 비워 둔다. */
	UPROPERTY(Config, EditAnywhere, Category = "Dressing")
	TArray<FLBGroundSet> GroundSets;

	/** 숲 구역(`Forest`)의 **나무** — 스펙이 `props=`를 안 적으면(여러 번 적으면 그만큼 자주). 밀도는 이것만 센다. */
	UPROPERTY(Config, EditAnywhere, Category = "Dressing")
	TArray<FName> ForestProps;

	/** 숲 바닥(덤불 · 고사리 · 쓰러진 통나무 · 그루터기 · 바위) — 나무 사이를 채운다. 스펙 `undergrowth=`가 덮는다. */
	UPROPERTY(Config, EditAnywhere, Category = "Dressing")
	TArray<FName> ForestUndergrowth;

	/**
	 * **숲 구역의 기본 밀도 — 헥타르당 나무**(빈터 빼기 전). 260 — 나무 사이 평균 6m, 30~60m 너머는 줄기에 가린다(설계한 숲 안 교전 거리).
	 * 처음에는 140에 덤불까지 세어 실제 나무가 헥타르당 37그루였고, 사진에서 숲이 아니라 공원이었다(2026-09-28 `tour`). 현실 숲(400~1000)만큼이면
	 * 교전이 10m가 되고 저사양이 못 버틴다.
	 */
	UPROPERTY(Config, EditAnywhere, Category = "Dressing", meta = (ClampMin = "1.0"))
	float ForestDensity = 260.f;

	/** 나무 하나에 숲 바닥 몇 개(0.6 — 나무 다섯에 셋). 스펙 `undergrowth_ratio=`가 덮는다. */
	UPROPERTY(Config, EditAnywhere, Category = "Dressing", meta = (ClampMin = "0.0"))
	float ForestUndergrowthRatio = 0.6f;

	/**
	 * **검사가 보는 숲**: 나무 한 그루 · 바닥 하나가 선 눈높이(1.6m)에서 가리는 폭(미터, `treescale` 1). 기본 `ForestProps` 여덟 중 가문비 셋(맨 아래 층
	 * 원뿔이 눈높이에서 2.8m) · 소나무 둘(2.5m) · 자작 둘(줄기 0.2m) · 활엽수 하나(0.34m)의 평균이 1.8, 바닥 여덟 중 덤불 둘(0.8m) · 바위 하나(2.2m)의
	 * 평균이 0.5 — 고사리 · 그루터기 · 통나무는 눈 밑이다. 소품 목록을 바꾸면 이것도 다시 잰다(`Tools/Blender/cb_props.py`의 치수).
	 */
	UPROPERTY(Config, EditAnywhere, Category = "Check", meta = (ClampMin = "0.0"))
	float ForestTreeSightWidth = 1.8f;

	UPROPERTY(Config, EditAnywhere, Category = "Check", meta = (ClampMin = "0.0"))
	float ForestUndergrowthSightWidth = 0.5f;

	/** 층마다 색을 넣을 머티리얼 벡터 파라미터(엔진 기본 재질은 `Color`). */
	UPROPERTY(Config, EditAnywhere, Category = "Blockout")
	FName ColorParameter = TEXT("Color");

	UPROPERTY(Config, EditAnywhere, Category = "Blockout")
	FName CollisionProfile = TEXT("BlockAll");

	/**
	 * **이름으로 더 막을 채널**(`Obstacle` 같은 프로젝트 채널). `BlockAll`은 새로 만든 채널을 그 채널의 기본값에 맡겨서, 기본이
	 * Ignore인 채널(엄폐 판정 같은)은 블록아웃을 통과했다.
	 */
	UPROPERTY(Config, EditAnywhere, Category = "Blockout")
	TArray<FName> ExtraBlockChannels;

	/**
	 * **판 중에 세운 맵에 내비메시를 굽는다.** 스펙 맵에는 에디터에서 구운 내비가 없어서 AI가 길을 못 찾았다(벽 뒤에 걸려
	 * 봇 시험 판이 한쪽으로 기울었다). 이 맵에만 동적 내비메시 하나와 맵 크기의 경계를 세운다 — 프로젝트 설정의 내비 생성
	 * 방식(정적)은 안 바꾼다. 다른 맵의 비용은 그대로다.
	 */
	UPROPERTY(Config, EditAnywhere, Category = "Navigation")
	bool bBuildNavigation = true;

	// ---------------------------------------------------------------- 검사

	/** 격자 한 칸(미터). 큰 맵은 칸이 300×300을 넘지 않게 저절로 커진다. */
	UPROPERTY(Config, EditAnywhere, Category = "Check", meta = (ClampMin = "0.1"))
	float CellSize = 0.5f;

	/** 선 눈높이 · 앉은 눈높이(미터). 이보다 높은 것이 시선을 막는다. */
	UPROPERTY(Config, EditAnywhere, Category = "Check")
	float EyeHeight = 1.6f;

	UPROPERTY(Config, EditAnywhere, Category = "Check")
	float CrouchEyeHeight = 1.0f;

	/** 이보다 낮은 턱은 넘어간다(미터). */
	UPROPERTY(Config, EditAnywhere, Category = "Check")
	float StepHeight = 0.45f;

	/** 사람 반지름(미터) — 이만큼 좁은 틈은 못 지나간다. */
	UPROPERTY(Config, EditAnywhere, Category = "Check")
	float AgentRadius = 0.4f;

	/** 이 거리(미터) 안에 앉은 눈높이보다 높은 것이 있으면 "엄폐가 있는 자리". 세 걸음 — 총을 맞기 시작한 뒤 닿을 수 있는 거리. */
	UPROPERTY(Config, EditAnywhere, Category = "Check")
	float CoverReach = 3.0f;

	/** "먼 시야" — 이보다 긴 직선 시야가 16방향 중 몇 개인지로 트인 정도를 잰다. */
	UPROPERTY(Config, EditAnywhere, Category = "Check")
	float LongSight = 40.f;

	/** 경고 문턱: 가장 긴 시야선(미터) · 트인 곳 비율 · 엄폐 비율 · 팀 간 거리 차이. */
	UPROPERTY(Config, EditAnywhere, Category = "Check")
	float WarnLongestSight = 80.f;

	UPROPERTY(Config, EditAnywhere, Category = "Check")
	float WarnExposedPercent = 35.f;

	UPROPERTY(Config, EditAnywhere, Category = "Check")
	float WarnMinCoverPercent = 30.f;

	UPROPERTY(Config, EditAnywhere, Category = "Check")
	float WarnTeamImbalancePercent = 10.f;

	const FLBKindMapping* FindKind(FName Kind) const;
};
