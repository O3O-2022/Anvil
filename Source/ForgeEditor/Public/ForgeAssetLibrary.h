#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "ForgeAssetLibrary.generated.h"

/**
 * **에셋 정리를 스크립트로**(에디터 전용). 파이썬의 `AssetTools`에는 넘겨주기(리다이렉터) 고치기가 없다 — 에셋을 합치거나(`consolidate_assets`)
 * 옮기면 옛 자리에 넘겨주기가 남고, 쓰는 쪽은 여전히 옛 이름을 가리킨다(헷갈리는 옛 물리 재질 열다섯이 지워지지 않았다, 2026-10-09).
 *
 *     unreal.ForgeAssetLibrary.fixup_redirectors(["/Game/Particles/BulletImpactVFX/PhysicsMaterials"])
 */
UCLASS()
class FORGEEDITOR_API UForgeAssetLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/**
	 * 폴더(아래까지)의 넘겨주기를 찾아 **그것을 쓰는 꾸러미를 불러 다시 저장한다** — 불러올 때 넘겨주기를 따라 새 대상에 이어지고, 저장하면 새 이름이 적힌다.
	 * 엔진의 `IAssetTools::FixupReferencers`는 헤드리스에서도 창 있는 에디터 시작 직후에도 내부 단정(`IsSet`)으로 죽었다(2026-10-09).
	 * 돌려주는 것: 다시 저장한 꾸러미 수. 넘겨주기 자체는 지우지 않는다 — 다음 실행에서 쓰는 곳이 없음을 보고 지운다(`OutRedirectors`).
	 */
	UFUNCTION(BlueprintCallable, Category = "Forge|Asset", meta = (ScriptName = "FixupRedirectors"))
	static int32 FixupRedirectors(const TArray<FString>& PackagePaths, TArray<FString>& OutRedirectors);

	/**
	 * 꾸러미(`/ALSV4_CPP/…/ALS_CharacterBP`) 안의 **모든 객체**에서 `From` 참조를 `To`로 바꾸고 저장한다(블루프린트면 다시 컴파일). 바꾼 객체 수.
	 * 합치기(`consolidate_assets`)가 "됐다"면서 블루프린트 하나의 참조를 안 바꿨다(옛 물리 재질 `PM_Skin`, 2026-10-09) — 엔진의 참조 바꾸기 아카이브를
	 * 꾸러미의 객체마다 직접 돌린다(부품 템플릿 · 그래프 핀 기본값까지).
	 */
	UFUNCTION(BlueprintCallable, Category = "Forge|Asset")
	static int32 ReplaceReferencesInPackage(const FString& PackageName, UObject* From, UObject* To);
};
