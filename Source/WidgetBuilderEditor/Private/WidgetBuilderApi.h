// Widget Builder — 창(GUI)이 쓰는 얇은 창구.

#pragma once

#include "CoreMinimal.h"

class UClass;
class UWidget;
class UWidgetBlueprint;

DECLARE_MULTICAST_DELEGATE_TwoParams(FWBLogEvent, const FString& /*Message*/, bool /*bWarning*/);

/**
 * **창과 콘솔은 같은 코드를 부른다.**
 *
 * 창이 자기 나름대로 다시 구현하면 둘이 갈라진다 — 콘솔에서는 되는데 창에서는 안 되는(또는 그 반대의) 일이 생기고,
 * 고칠 때마다 두 곳을 고쳐야 한다. 그래서 창은 `Run`으로 **명령 문자열을 그대로** 넘긴다.
 *
 * 다만 속성을 하나하나 만지는 것은 명령으로 주고받을 일이 아니다. 그쪽은 언리얼의 디테일 패널을 그대로 붙이고,
 * 여기서는 **대상과 알림**만 오간다.
 */
namespace WBApi
{
	/** `WB.<Command> <Args…>`와 똑같이 실행한다. */
	void Run(const FString& Command, const TArray<FString>& Args);

	/** 접두어로 시작하는 C++ 부모로 만든 위젯 블루프린트의 경로. 창의 목록에 쓴다. */
	TArray<FString> ListGenerated(const FString& Prefix);

	/** `WB.Use`로 고른 대상의 이름(없으면 빈 문자열). */
	FString CurrentTargetName();

	/** `WB.Use`로 고른 대상. 창이 트리와 디테일 패널을 채우는 데 쓴다. */
	UWidgetBlueprint* CurrentTarget();

	/** 지금 테마 이름. */
	FString CurrentThemeName();

	/**
	 * **창에서 무언가를 고쳤다.** 블루프린트를 더럽히고 필요하면 다시 컴파일한다.
	 * @param bStructural 위젯을 더하거나 뺐으면 참(트리가 바뀌었다). 값만 바꿨으면 거짓
	 */
	void NotifyChanged(bool bStructural);

	/** `WB.Add`에 넣을 수 있는 위젯 종류 전부(추상 · 폐기 제외). 이름순. */
	TArray<UClass*> GetAddableWidgetClasses();

	/** 그 위젯의 슬롯(부모 칸) 객체. 앵커 · 여백 · 정렬이 여기 들어 있다. 없으면 nullptr. */
	UObject* GetSlotObject(UWidget* Widget);

	/** 빌더가 찍는 말. 창이 이 소리를 받아 로그 칸에 보여 준다. */
	FWBLogEvent& OnLog();
}
