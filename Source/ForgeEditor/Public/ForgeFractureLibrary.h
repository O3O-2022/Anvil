#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "ForgeFractureLibrary.generated.h"

class UGeometryCollection;

/**
 * **미리 깨 둔 상자(Geometry Collection)를 스크립트로 굽는다**(에디터 전용). 시뮬레이션 자료를 짓는 함수(`CreateSimulationData`)가 에디터에만 있어 게임 안에서는 못 만든다 —
 * 그리고 편집기의 Fracture 도구는 창에서 손으로 눌러야 해서, 헤드리스로 다시 만들 길이 없었다.
 *
 *     unreal.ForgeFractureLibrary.make_fractured_box("/Game/Model/Destruction/GC_CB_Panel", unreal.Vector(30, 300, 300), 48, 7)
 *
 * 저장까지 한다. 조각 자리는 씨앗으로 정해져 서버 · 손님이 같은 조각을 갖는다.
 */
UCLASS()
class FORGEEDITOR_API UForgeFractureLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/**
	 * 크기 `SizeCm`의 상자를 `Pieces` 조각으로(보로노이). 잠들면 사라지게 해 둔다(`SleepSeconds` 뒤 `FadeSeconds`에 걸쳐 — 0이면 안 사라짐).
	 * 있는 에셋은 덮어쓴다. 실패하면 null.
	 * `CenterBias` — 0이면 조각 크기가 고르다. 클수록 씨앗이 가운데로 몰려 가운데는 잘게 · 가장자리는 큰 덩어리(폭심 둘레가 잘게 부서지는 결).
	 * `DepthSpread` — 씨앗이 두께 쪽으로 퍼지는 몫(1 = 상자 두께 전부). 작으면 조각 대부분이 두께를 통째로 가진 덩어리가 된다(얇은 판 조각이 덜 나온다).
	 */
	UFUNCTION(BlueprintCallable, Category = "Forge|Fracture")
	static UGeometryCollection* MakeFracturedBox(const FString& AssetPath, FVector SizeCm, int32 Pieces, int32 Seed, float SleepSeconds = 3.f, float FadeSeconds = 1.5f, float CenterBias = 0.f, float DepthSpread = 1.f);
};
