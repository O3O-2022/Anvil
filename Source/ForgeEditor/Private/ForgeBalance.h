// Forge — 수치표(설정의 기반 클래스 × 칸)를 블루프린트와 맞대는 일. 창의 "무기 수치" 탭과 Forge.Balance.* 명령이 같이 쓴다.

#pragma once

#include "CoreMinimal.h"

class FForgeOverrideTable;
class UBlueprint;
class UStruct;

struct FForgeBalanceRow
{
	TWeakObjectPtr<UBlueprint> Blueprint;
	/** 표의 절 이름(블루프린트 이름). */
	FString Section;
};

namespace ForgeBalance
{
	/** 설정의 표 파일. */
	FForgeOverrideTable& Table();

	/** 기반 클래스의 자식 블루프린트들(설정의 `BalanceExclude` 제외). 이름순. */
	TArray<FForgeBalanceRow> CollectRows();

	/** 보여 줄 칸들 — 설정에 적힌 것, 없으면 표에 적힌 칸을 모은 것. */
	TArray<FString> Columns();

	/** 수치 구조체(설정의 `BalanceStructProperty`)의 종류. 못 찾으면 nullptr. */
	const UStruct* StatsStruct();

	/** 블루프린트 값 위에 표를 얹은 실제 값(게임이 쓰는 값). */
	FString EffectiveValue(const FForgeBalanceRow& Row, const FString& Column);

	/** 표 없이 블루프린트에 적힌 값. */
	FString BlueprintValue(const FForgeBalanceRow& Row, const FString& Column);

	/** 이 칸을 표가 직접(이 절에서) 정하는지. 부모 절에서 온 값은 거짓. */
	bool IsOverridden(const FForgeBalanceRow& Row, const FString& Column);

	/** 값을 적고 파일을 저장한다. 플레이 중이면 게임에도 바로 건다. */
	void SetValue(const FForgeBalanceRow& Row, const FString& Column, const FString& Value);

	/** 플레이 중인 게임에 설정의 다시 읽기 명령을 친다. */
	void PushToPlaySession();

	/** 표의 값을 블루프린트 기본값에 **구워 넣고** 저장한다. 표는 그대로 정본으로 남는다. 구운 블루프린트 수. */
	int32 BakeIntoBlueprints();

	/** 블루프린트의 지금 값을 표로 **가져온다**(그 칸들만). 손으로 맞춘 블루프린트 값을 텍스트로 옮길 때. */
	int32 ImportFromBlueprint(const FForgeBalanceRow& Row, const TArray<FString>& InColumns);
}
