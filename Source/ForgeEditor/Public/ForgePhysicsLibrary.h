#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "ForgePhysicsLibrary.generated.h"

class UPhysicsAsset;

/**
 * **피직스 에셋을 스크립트로 읽고 고친다**(에디터 전용). 파이썬에서는 몸 조각 목록(`SkeletalBodySetups`) · 관절 목록(`ConstraintSetup`)이 안 열려서
 * (`Failed to find property 'skeletal_body_setups'`, 2026-10-10) 래그돌의 관절 한계 · 무게를 보려면 에디터를 손으로 열어야 했다.
 *
 *     asset = unreal.load_asset("/Game/.../PA_Mannequin")
 *     print(unreal.ForgePhysicsLibrary.describe_physics_asset(asset))
 *     unreal.ForgePhysicsLibrary.set_constraint_limits(asset, "calf_l", 0, 5, 70)   # 무릎: 옆으로 안 꺾이게
 *     unreal.EditorAssetLibrary.save_loaded_asset(asset)
 *
 * 고치는 함수는 에셋을 더럽히기만 한다 — 저장은 부르는 쪽이(여러 개를 고친 뒤 한 번).
 */
UCLASS()
class FORGEEDITOR_API UForgePhysicsLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/**
	 * 몸 조각(뼈 · 모양 · 무게 kg · 감쇠)과 관절(아이 뼈 ← 부모 뼈 · 한계 각 · 모터)을 한 줄씩. 무게는 덮어쓴 값이 없으면 모양 부피 × 물리 재질 밀도로 센 값.
	 * 줄 꼴: `body <뼈> <모양> mass=<kg> lin=<감쇠> ang=<감쇠>` · `joint <아이> <- <부모> swing1=<L|F|X><각> swing2=… twist=… drive=<세기>/<감쇠>`
	 * (L = 한계 · F = 자유 · X = 잠김)
	 */
	UFUNCTION(BlueprintCallable, Category = "Forge|Physics")
	static FString DescribePhysicsAsset(UPhysicsAsset* Asset);

	/**
	 * 아이 뼈로 관절을 찾아 한계 각(도)을 건다. 0 = 잠금, 180 이상 = 자유, 음수 = 그 축은 안 건드린다.
	 * 사람 관절을 한 축으로만 꺾이게(무릎 · 팔꿈치) 하거나 목 · 허리가 뒤로 접히지 않게 줄일 때.
	 */
	UFUNCTION(BlueprintCallable, Category = "Forge|Physics")
	static bool SetConstraintLimits(UPhysicsAsset* Asset, FName ChildBone, float Swing1Degrees, float Swing2Degrees, float TwistDegrees);

	/** 몸 조각의 무게(kg)를 덮어쓴다. 0 이하면 덮어쓰기를 풀어 부피 × 밀도로 되돌린다. */
	UFUNCTION(BlueprintCallable, Category = "Forge|Physics")
	static bool SetBodyMass(UPhysicsAsset* Asset, FName Bone, float MassKg);

	/** 몸 조각의 감쇠(직선 · 회전). 음수면 안 건드린다. */
	UFUNCTION(BlueprintCallable, Category = "Forge|Physics")
	static bool SetBodyDamping(UPhysicsAsset* Asset, FName Bone, float LinearDamping, float AngularDamping);
};
