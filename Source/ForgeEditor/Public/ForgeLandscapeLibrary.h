#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "ForgeLandscapeLibrary.generated.h"

class ALandscape;
class ULandscapeLayerInfoObject;
class UMaterialInterface;
class UPhysicalMaterial;

/**
 * **랜드스케이프를 스크립트로**(에디터 전용 — 대기열 322). 파이썬에는 높이 표로 랜드스케이프를 세우는 길이 없다(에디터의 "새 랜드스케이프" 창만):
 *
 *     info = unreal.ForgeLandscapeLibrary.make_layer_info("/Game/…/LI_Grass", "Grass", pm)
 *     land = unreal.ForgeLandscapeLibrary.create_landscape(ctx, corner, 100.0, 63, cx, cy, heights_cm, material, [info, …], 0)
 *
 * 세운 것은 **편집 층 없는**(`bCanHaveLayersContent` 끔) 랜드스케이프 — 편집 층은 GPU로 합쳐서 헤드리스(-nullrhi) 굽기에서 높이가 안 들어간다.
 * 조각 · 칠 도구는 그대로 된다(사람이 에디터에서 다듬는다).
 */
UCLASS()
class FORGEEDITOR_API UForgeLandscapeLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** 칠 층 정보 에셋 — 있으면 물리 재질만 맞춘다. 저장은 부른 쪽. */
	UFUNCTION(BlueprintCallable, Category = "Forge|Landscape")
	static ULandscapeLayerInfoObject* MakeLayerInfo(const FString& AssetPath, FName LayerName, UPhysicalMaterial* PhysMaterial);

	/**
	 * 높이 표(cm, 정점 `ComponentsX*QuadsPerComponent+1` × `ComponentsY*…+1`, 줄마다 X)로 랜드스케이프를 세운다. `Corner` = 남서 구석(월드 cm),
	 * `QuadCm` = 칸 크기. 높이 범위 ±256m(Z 배율 100). `Layers`를 칠 층으로 걸고 `FillLayer` 번째를 온통 칠한다. 실패하면 null.
	 */
	UFUNCTION(BlueprintCallable, Category = "Forge|Landscape", meta = (WorldContext = "WorldContext"))
	static ALandscape* CreateLandscape(UObject* WorldContext, FVector Corner, float QuadCm, int32 QuadsPerComponent, int32 ComponentsX, int32 ComponentsY,
		const TArray<float>& HeightsCm, UMaterialInterface* Material, const TArray<ULandscapeLayerInfoObject*>& Layers, int32 FillLayer);

	/**
	 * 칠 층 하나를 정점 네모(`X1,Y1` ~ `X2,Y2`, 랜드스케이프 정점 좌표)에 칠한다 — `Alpha`는 줄마다 X, 0 ~ 255. 지금 칠과 큰 쪽을 쓰고 다른 층은
	 * 그만큼 줄인다(무게 합 1). 0인 곳은 그대로라 패치 둘레를 넓게 줘도 된다. 대기열 947(땅 재질 패치 — `cb_make_landscape.py --paint`).
	 */
	UFUNCTION(BlueprintCallable, Category = "Forge|Landscape")
	static bool PaintLayerAlpha(AActor* Landscape, ULandscapeLayerInfoObject* Layer, int32 X1, int32 Y1, int32 X2, int32 Y2, const TArray<uint8>& Alpha);

	/**
	 * 칠 층 하나의 무게를 **그대로** 넣는다(다른 층을 안 줄인다) — 정점마다 모든 층의 합이 255가 되게 부른 쪽이 나눠 준다. 규칙으로 계산한
	 * 무게 그림(비탈 · 길 · 마당 · 물가 · 잡음)을 한꺼번에 넣을 때(대기열 947 ⑥). 층을 차례로 덧칠하면 뒤 층이 앞 층을 깎아 차례가 결과를 바꿨다.
	 */
	UFUNCTION(BlueprintCallable, Category = "Forge|Landscape")
	static bool SetLayerWeight(AActor* Landscape, ULandscapeLayerInfoObject* Layer, int32 X1, int32 Y1, int32 X2, int32 Y2, const TArray<uint8>& Weight);

	/** 진단 — 부품마다 칠 층 할당(층 이름) · 무게 그림 수 · 재질 인스턴스 수, 랜드스케이프의 목표 층. 땅이 검게 나오면(무게 0) 여기부터. */
	UFUNCTION(BlueprintCallable, Category = "Forge|Landscape")
	static FString DescribeLandscape(AActor* Landscape);
};
