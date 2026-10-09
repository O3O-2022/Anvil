#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "ForgeMaterialLibrary.generated.h"

class UMaterial;
class UMaterialExpression;

/**
 * **파이썬이 못 하는 머티리얼 그래프 일**(에디터 전용). UE 5.5 파이썬은 머티리얼의 노드 목록을 못 읽는다(`Expressions`가 보호 속성 —
 * `MaterialEditingLibrary`에는 만들기 · 잇기 · 지우기만 있다). 그래서 이미 넣은 노드를 다시 찾아 잇거나 겹쳐 넣지 않으려면 여기를 부른다:
 *
 *     unreal.ForgeMaterialLibrary.get_material_expressions(mat)
 *     unreal.ForgeMaterialLibrary.find_material_expressions_of_class(mat, unreal.MaterialExpressionFirstPersonOutput)
 */
UCLASS()
class FORGEEDITOR_API UForgeMaterialLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** 머티리얼 그래프의 모든 노드(주석 · 경로 점 포함). */
	UFUNCTION(BlueprintCallable, Category = "Forge|Material")
	static TArray<UMaterialExpression*> GetMaterialExpressions(UMaterial* Material);

	/** 그 클래스(하위 포함)의 노드만. */
	UFUNCTION(BlueprintCallable, Category = "Forge|Material")
	static TArray<UMaterialExpression*> FindMaterialExpressionsOfClass(UMaterial* Material, TSubclassOf<UMaterialExpression> ExpressionClass);

	/**
	 * 머티리얼 출력 핀을 **이름으로** 잇는다(`WorldPositionOffset` · `PixelDepthOffset` · `Displacement` …). 파이썬의 `MaterialProperty`에는 숨은 값이라
	 * 월드 위치 오프셋 핀이 없다(`MP_BASE_COLOR` 등 14개만).
	 */
	UFUNCTION(BlueprintCallable, Category = "Forge|Material")
	static bool ConnectMaterialPropertyByName(UMaterialExpression* From, const FString& FromOutputName, const FString& PropertyName);

	/** 출력 핀에 이어진 노드와 그 출력 이름(없으면 None). */
	UFUNCTION(BlueprintCallable, Category = "Forge|Material")
	static UMaterialExpression* GetMaterialPropertyInputByName(UMaterial* Material, const FString& PropertyName, FString& OutOutputName);

	/**
	 * 지금 RHI 수준(SM5)으로 셰이더를 굽고 **컴파일 오류 줄**을 돌려준다(비면 통과). 게임 로그에는 "Failed to compile Material … Default Material will be used"만
	 * 남고 까닭이 없다 — 스크립트로 지은 재질(커스텀 노드 · 정점 셰이더 그림 읽기)은 이것으로 먼저 본다
	 */
	UFUNCTION(BlueprintCallable, Category = "Forge|Material")
	static TArray<FString> GetMaterialCompileErrors(UMaterial* Material);
};
