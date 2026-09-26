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

	/** 이름표에서 찾는다. 없으면 nullptr. */
	UMaterialInterface* FindMaterial(FName Name) const;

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
