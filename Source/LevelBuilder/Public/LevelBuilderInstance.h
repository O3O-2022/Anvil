// Level Builder

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "LevelBuilderSpec.h"
#include "LevelBuilderInstance.generated.h"

class UInstancedStaticMeshComponent;

/**
 * **땅 덧칠** — 스펙 지형 위에 더하는 높이와 칸마다의 재질(게임 안 편집기의 붓 · 칠하기, 맵 폴더의 `height.png` · `paint.png`).
 * 격자는 지형과 같다(정점 `NX × NY`, 칸 `Terrain cell()`). 칠은 정점 (x, y)의 북동쪽 칸 — 마지막 줄 · 칸은 안 쓴다(배열을 하나로 두려고).
 * 스펙 글자가 아니라 따로 받는 까닭: 칸 6만 개의 숫자를 글자 줄로 들고 다니면 스펙이 수 MB가 되고, 붓질마다 다시 읽게 된다.
 */
struct LEVELBUILDER_API FLBTerrainOverlay
{
	int32 NX = 0;
	int32 NY = 0;
	/** 더할 높이(cm) — 비거나 크기가 다르면 안 더한다. */
	TArray<float> HeightCm;
	/** 칸 재질 번호 — 0 = 지형 바탕 재질, k = `PaintMaterials[k - 1]`. */
	TArray<uint8> Paint;
	/** 칠 번호 → 설정 `Materials`의 이름. */
	TArray<FName> PaintMaterials;

	bool HasHeights() const { return NX > 1 && NY > 1 && HeightCm.Num() == NX * NY; }
	bool HasPaint() const { return NX > 1 && NY > 1 && Paint.Num() == NX * NY; }
	bool IsEmpty() const { return !HasHeights() && !HasPaint(); }
};

/**
 * **스펙 한 장을 세운 것.** 레벨에 놓고 `Spec Name`을 적으면 에디터에서 바로 블록아웃이 서고, 판 중에는 서버가 세워 복제한다.
 *
 * 블록아웃은 **층마다 인스턴스 메쉬 하나**다(바닥 · 울타리/벽 · 덩어리 · 낮은 엄폐 · 높은 엄폐 · 판) — 상자가 수백 개여도 그리기는
 * 여섯 번이다. 저사양이 목표인 게임에서 블록아웃이 프레임을 먹으면 검사가 거짓말을 한다.
 *
 * 멀티: **복제하는 것은 스펙 글자뿐**(`SpecText`). 손님은 같은 글자로 같은 벽을 세운다 — 위치 수백 개를 보내지 않는다. 본진 ·
 * 거점 같은 게임 액터는 서버만 세운다(제 복제는 그 액터 몫).
 */
UCLASS(meta = (DisplayName = "Level Builder Instance"))
class LEVELBUILDER_API ALevelBuilderInstance : public AActor
{
	GENERATED_BODY()

public:
	ALevelBuilderInstance();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;
	/** 판 중 세운 게임 액터(물 · 본진 …)도 같이 치운다 — 게임 안 편집기가 땅을 다시 세울 때마다 옛 물이 남아 겹겹이 쌓였다. */
	virtual void Destroyed() override;

	/** 서버: 스펙 파일(`<Spec Directory>/<이름>.lvl`)을 읽어 세운다. 게임 액터까지 **지금** 세운다 — 게임 모드의 `InitGame`에서 불러야 본진이 첫 배치에 잡힌다. */
	static ALevelBuilderInstance* SpawnFromSpec(UWorld* World, const FString& SpecName, FString& OutError);

	/**
	 * 서버: **스펙 글자를 바로** 세운다(파일 없이 — 게임이 제 파일에 글자를 품고 다닐 때, 패키지에는 `Config/Levels`가 없다).
	 * `bNavigation`이면 설정(`bBuildNavigation`)대로 내비 경계 · 내비메시까지. 편집 중에는 끄고 판에서만 켠다.
	 */
	static ALevelBuilderInstance* SpawnFromSpecText(UWorld* World, const FString& SpecName, const FString& Text, bool bNavigation, FString& OutError,
		const FLBTerrainOverlay* Overlay = nullptr);

	// ---- 땅 덧칠(게임 안 편집기 — 붓질 동안 덩어리만 다시 짓는다)

	/** 지형 격자(정점 수 · 칸 cm). 지형이 없으면 거짓. 원점은 맵 남서 구석(−크기/2). */
	bool GetTerrainGrid(int32& OutNX, int32& OutNY, double& OutCellCm) const;
	/** 스펙만으로 낸 높이(cm, 덧칠 전). */
	const TArray<float>& GetTerrainBaseHeights() const { return TerrainBase; }
	/** 지금 땅 높이(cm, 바탕 + 덧칠). */
	const TArray<float>& GetTerrainHeightsCm() const { return TerrainHeights; }
	FLBTerrainOverlay& AccessTerrainOverlay() { return TerrainOverlay; }
	const FLBTerrainOverlay& GetTerrainOverlay() const { return TerrainOverlay; }
	/**
	 * 정점 `X0..X1 × Y0..Y1`(포함)의 높이를 덧칠로 다시 셈하고 **닿은 조각만** 다시 짓는다(법선이 이웃을 보니 한 칸 넓게).
	 * 돌려준 값은 다시 지은 조각 수. 편집 중(`bSkipNavigation`)에는 충돌을 뒤에서 굽는다 — 붓질 프레임이 충돌 굽기를 기다리지 않게.
	 */
	int32 RefreshTerrainRect(int32 X0, int32 Y0, int32 X1, int32 Y1);

	/** 파일을 찾아 읽는다. 이름만 주면 설정 폴더, 경로면 그대로. */
	static bool LoadSpecText(const FString& SpecName, FString& OutText, FString& OutPath);

	/** 에디터: 이 이름의 스펙을 세운다. 파일을 고친 뒤 `LB.Reload`로 다시. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Level Builder")
	FString SpecName;

	/** 에디터: 게임 액터(본진 · 거점)도 판이 시작할 때 세운다. 끄면 블록아웃만 — 게임 액터를 손으로 놓은 레벨. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Level Builder")
	bool bSpawnGameplayActors = true;

	/** 스펙 파일을 다시 읽어 세운다. 파이썬에서도(`cb_rebake_gameplay.py` — 에디터는 맵에 저장된 글자가 있으면 파일을 안 읽어 옛 스펙으로 굳혔다). */
	UFUNCTION(CallInEditor, BlueprintCallable, Category = "Level Builder")
	void Reload();

	/**
	 * 에디터: 게임 액터(본진 · 거점 · 탈것 · 거치 무기 …)를 **이 레벨에 저장되는 액터로** 세우고 `bSpawnGameplayActors`를 끈다.
	 * 스펙을 진짜 맵(`.umap`)으로 굳힐 때 — 자리를 에디터에서 보고 옮길 수 있다. 돌려준 값은 세운 수.
	 */
	UFUNCTION(CallInEditor, BlueprintCallable, Category = "Level Builder")
	int32 BakeGameplayActors();

	const FLBLevelSpec& GetSpec() const { return Spec; }

	/** 지형 높이(cm, 이 액터 기준) — 지형이 없거나 맵 밖이면 0. 소품 · 게임 액터를 땅에 앉힐 때. `GroundLandscape`가 있으면 그 높이. */
	float GetTerrainHeight(const FVector2D& LocalCm) const;

	/**
	 * **손으로 다듬는 땅**(대기열 322 — 사용자 "랜드스케이프 기능, 내가 엔진에서 수정하기 쉬운 형태로"). 맵을 굳힐 때 스펙 지형을 진짜 랜드스케이프로
	 * 구워(`cb_make_landscape.py`) 여기 건다. 걸려 있으면 레벨 빌더는 제 지형 메쉬 · 바닥 상자를 안 짓고, 소품 · 게임 액터(본진 · 거점 · 탈것)를
	 * **랜드스케이프 높이에** 앉힌다 — 에디터의 조각 도구로 언덕을 깎으면 다음 판부터 그 위에 선다. 건물 · 벽은 스펙 높이 그대로(굽기가 그 밑을 눌러 둔다).
	 * 비우면 예전처럼 스펙으로 짓는다.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Level Builder")
	TObjectPtr<AActor> GroundLandscape;

	/** 굽기용: 스펙 지형 높이(cm, 이 액터 기준) — 정점 `(QuadsX+1) × (QuadsY+1)`, 칸 `QuadCm`, 맵 남서 구석(−크기/2)부터 줄마다 X. 지형이 없으면 0. */
	UFUNCTION(BlueprintCallable, Category = "Level Builder")
	TArray<float> SampleSpecTerrain(float QuadCm, int32 QuadsX, int32 QuadsY) const;

	/** 맵 크기(cm) · 바닥 이름표(지형 `mat=` 또는 `Level floor=`, 없으면 층 기본) — 굽기가 칠 층을 고른다. */
	UFUNCTION(BlueprintCallable, Category = "Level Builder")
	FVector2D GetSpecSizeCm() const { return Spec.Size * 100.0; }
	UFUNCTION(BlueprintCallable, Category = "Level Builder")
	FName GetGroundMaterialName() const;

	/**
	 * 지형 높이 표(cm, 정점 `OutNX × OutNY`, 칸 `Spec.TerrainCell` m, 맵 구석부터) — 액터 없이 스펙만으로. 지형이 없으면 빈 배열.
	 * 검사(`LB.Check`)가 언덕이 가리는 시야를 같은 식으로 재려고 따로 뺐다 — 식이 둘이면 검사와 맵이 어긋난다.
	 */
	static TArray<float> ComputeTerrainHeights(const FLBLevelSpec& InSpec, int32& OutNX, int32& OutNY);
	const TArray<FString>& GetErrors() const { return Errors; }
	/** 실내 빛을 숨기거나 보인다(`lb.InteriorLights`를 바꿀 때). 빛 수를 돌려준다. */
	int32 SetInteriorLightsVisible(bool bVisible);

private:
	/** 서버가 채우고 손님에게 간다. */
	UPROPERTY(ReplicatedUsing = OnRep_SpecText)
	FString SpecText;

	UFUNCTION()
	void OnRep_SpecText();

	void ApplySpecText(const FString& Text);

	/**
	 * **덧칠 파일을 읽는다**(`Terrain … overlay=<이름>` — 게임 안 편집기의 `.lvl` 내보내기). 스펙 파일 옆 그림에서 읽고, 굽기(`.umap`)를 위해
	 * 아래 저장 칸에 베낀다 — 쿠킹한 판에는 `.lvl`도 그림도 없어서 맵에 저장된 숫자로 다시 짓는다. 코드가 넘긴 덧칠(편집기)이 있으면 안 읽는다.
	 */
	void LoadOverlayFromSpec();
	UPROPERTY()
	int32 SavedOverlayNX = 0;
	UPROPERTY()
	int32 SavedOverlayNY = 0;
	UPROPERTY()
	TArray<float> SavedOverlayHeightCm;
	UPROPERTY()
	TArray<uint8> SavedOverlayPaint;
	UPROPERTY()
	TArray<FName> SavedOverlayMaterials;
	/** 코드가 `SpawnFromSpecText`로 덧칠을 넘겼나(그때는 파일 · 저장 칸을 안 본다). */
	bool bOverlayFromCode = false;

	/** 이 판에서 한 번이라도 세웠나(저장 안 함) — 쿠킹한 게임은 맵에 놓인 액터의 구성 스크립트를 다시 돌리지 않아 `BeginPlay`가 세운다. */
	bool bBuiltThisSession = false;
	void BuildGeometry();
	void SpawnGameplayActors();
	/** 게임 액터 세우기의 몸통 — `bIntoLevel`이면 에디터 레벨에 저장되는 액터로(주인 없음 · 폴더 · 이름표). */
	int32 SpawnGameplayActorsInternal(bool bIntoLevel);

	UPROPERTY(VisibleAnywhere, Category = "Level Builder")
	TArray<TObjectPtr<UInstancedStaticMeshComponent>> BlockLayers;

	/** 머티리얼을 따로 받은 물건들의 층(`층:머티리얼`마다 하나). 스펙에서 다시 지어지므로 저장하지 않는다. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UInstancedStaticMeshComponent>> MaterialLayers;
	TArray<FString> MaterialLayerKeys;

	/** 소품 이름마다 인스턴스 메쉬 하나(`Prop` 줄 · 꾸미기). 스펙에서 다시 지어진다. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UInstancedStaticMeshComponent>> PropLayers;
	TArray<FName> PropLayerNames;
	/**
	 * 소품 층 — **종류 × 1km 칸**마다 하나. 맵 전체에 종류당 하나면 내비 타일 하나를 지을 때마다 그 종류의 인스턴스 전부(8km 맵 13만 개)를 뒤졌고, 판 중 내비
	 * 생성이 게임 스레드 프레임당 300ms를 넘었다. 칸이면 타일이 제 둘레 칸만 본다.
	 */
	UInstancedStaticMeshComponent* GetPropLayer(FName PropName, FIntPoint Chunk = FIntPoint::ZeroValue);
	/** 스펙의 `Prop` 줄 + 저절로 꾸미기(`ULevelBuilderSettings`의 Dressing). */
	void BuildProps();

	/**
	 * **실내 빛**(대기열 82) — 가구 펼치기가 `Light=1`을 단 천장 등마다 점광 하나(그림자 — 대기열 86)(`LevelBuilderLights.cpp`). 손님도 같은 스펙으로 같은 빛을
	 * 세운다(보이는 것뿐이라 복제하지 않는다), 전용 서버는 안 세운다. `lb.InteriorLights 0`이면 숨긴다(화질 최저 단계가 끈다).
	 */
	void BuildInteriorLights();
	/**
	 * **건물 기초**(대기열 86, `LevelBuilderFoundation.cpp`) — 건물 발자국(`Clear` · `Footprint`) 밑 땅을 재어 가장 낮은 땅까지 기초 상자를 내린다.
	 * 건물은 스펙 높이에 서고 땅은 따로 구워져(랜드스케이프) 둘이 어긋나면 비탈 쪽 밑이 비어 건물이 떠 보였다.
	 */
	void BuildFoundation(const FLBShape& Footprint);
	UPROPERTY(Transient)
	TArray<TObjectPtr<class UPointLightComponent>> InteriorLights;
	/** 꾸미기가 엄폐를 덮을 수 있나(그 소품이 설정에 있나) — 덮으면 상자는 보이지 않는 충돌만 남는다. */
	bool WillDressCover(const FLBShape& Shape) const;

	/** 층 부품 하나를 메쉬 · 충돌 · 머티리얼로 맞춘다. */
	void ConfigureLayer(UInstancedStaticMeshComponent* Component, int32 Layer, FName MaterialName);
	UInstancedStaticMeshComponent* GetMaterialLayer(int32 Layer, FName MaterialName);

	UPROPERTY(Transient)
	TArray<TObjectPtr<AActor>> SpawnedActors;

	/** 지형 메쉬(`Terrain` 줄) — 스펙에서 다시 지어진다(같은 씨앗이면 같은 땅 — 손님도 스스로 짓는다). */
	UPROPERTY(Transient)
	TObjectPtr<class UProceduralMeshComponent> TerrainMesh;

	/**
	 * **지형 조각** — 칸 40 × 40마다 부품 하나(`TerrainMesh`가 첫 조각). 맵 전체가 메쉬 하나면 내비 타일 하나를 지을 때마다 그 전체(8km 맵에서 삼각형 20만)를
	 * 훑어서, 판 중 내비 생성이 게임 스레드 프레임당 500ms였다. 조각이면 타일이 제 둘레 조각만 본다 — 그리기도 조각마다 화면 밖을 버린다.
	 */
	UPROPERTY(Transient)
	TArray<TObjectPtr<class UProceduralMeshComponent>> TerrainChunks;
	TArray<float> TerrainHeights;
	/** 덧칠 전 높이(`TerrainHeights` = 이것 + 덧칠). */
	TArray<float> TerrainBase;
	FLBTerrainOverlay TerrainOverlay;
	int32 TerrainNX = 0;
	int32 TerrainNY = 0;
	int32 TerrainChunksX = 0;
	FName TerrainMaterialName;
	void BuildTerrain();
	/** 조각 하나(칸 40 × 40)를 칠 번호마다 한 구역으로 짓는다. */
	void BuildTerrainChunk(int32 CX, int32 CY, bool bAsyncCollision);

	/** 맵 밖 땅(`Level … outskirts(…)` · `bounds=open`, 대기열 935 · 947) — 조각 넷(동서남북 띠). 걸을 수 없는 겉모습뿐이지만 충돌은 있다(비행기가 산을 뚫지 않게). */
	UPROPERTY(Transient)
	TArray<TObjectPtr<class UProceduralMeshComponent>> OutskirtChunks;
	void BuildOutskirts();

	FLBLevelSpec Spec;
	TArray<FString> Errors;
	bool bGameplaySpawned = false;
	/** `SpawnFromSpecText(… bNavigation=false)` — 판이 시작할 때도 내비를 안 세운다(게임 안 편집기). */
	bool bSkipNavigation = false;
};
