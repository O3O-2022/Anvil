// Forge — 엔진 조작. 콘솔 명령(Forge.*) · 부탁 파일 · 창이 모두 이것을 부른다.

#pragma once

#include "CoreMinimal.h"

class UBlueprint;
class UEdGraph;
class UEdGraphNode;
class UEdGraphPin;

DECLARE_MULTICAST_DELEGATE_TwoParams(FForgeLogEvent, const FString& /*Message*/, bool /*bWarning*/);

/**
 * **같은 일을 한 곳에서.** 창의 버튼 · 콘솔 명령 · 부탁 파일의 한 줄이 전부 `Run`을 거친다. 창이 제 나름대로 다시 구현하면
 * "콘솔에서는 되는데 창에서는 안 되는" 일이 생긴다(위젯 빌더에서 겪었다 — `WidgetBuilderApi.h`).
 */
namespace ForgeOps
{
	/** `Forge.<Command> <Args…>`와 똑같이. 명령 이름은 `Asset.Create`처럼 `Forge.`를 뗀 것. */
	void Run(const FString& Command, const TArray<FString>& Args);

	/** 한 줄을 통째로(`Forge.Asset.List /Game` 또는 아무 콘솔 명령). Forge 명령이 아니면 에디터 콘솔로 넘긴다. */
	void RunLine(const FString& Line);

	/** 명령 이름들(도움말 · 자동 완성). */
	TArray<FString> GetCommandNames();

	void Say(const FString& Message);
	void Warn(const FString& Message);
	FForgeLogEvent& OnLog();

	// ---- 창이 직접 쓰는 것
	/** 에셋 경로(`/Game/X/BP_Y` 또는 `BP_Y`만)로 연다. 이름만 주면 레지스트리에서 찾는다. */
	UObject* LoadAssetByName(const FString& NameOrPath);
	UBlueprint* LoadBlueprint(const FString& NameOrPath);
	/** 속성을 적을 대상 — 블루프린트면 클래스 기본값, 아니면 그 에셋. */
	UObject* EditTargetOf(UObject* Asset);

	/** 객체의 속성 경로(`Stats.Combat.Damage`, `Mesh.RelativeScale3D`, `Tags[0]`)에 텍스트 값을 넣는다. */
	bool SetProperty(UObject* Object, const FString& Path, const FString& Value, FString& OutError);
	bool GetProperty(UObject* Object, const FString& Path, FString& OutValue);

	/** 그 블루프린트의 모든 그래프(이벤트 그래프 · 함수 · 매크로). */
	TArray<UEdGraph*> GetGraphs(UBlueprint* Blueprint);
	/** `#3`(모든 그래프를 이은 순번) 또는 GUID 앞 8글자. */
	UEdGraphNode* FindNode(UBlueprint* Blueprint, const FString& Id);
	/** 노드를 사람이 부를 이름(`#3 a1b2c3d4`). */
	FString NodeId(UBlueprint* Blueprint, const UEdGraphNode* Node);
	/** 핀 기본값을 넣는다(스키마가 검사한다). */
	bool SetPinDefault(UBlueprint* Blueprint, UEdGraphPin* Pin, const FString& Value, FString& OutError);
	/** 핀의 기본값을 사람이 읽을 글자로. */
	FString PinDefaultText(const UEdGraphPin* Pin);

	/** 블루프린트를 고쳤다 — 더럽히고 컴파일한다(노드 · 핀 · 변수를 바꿨으면 컴파일해야 게임이 새 값을 쓴다). */
	void TouchBlueprint(UBlueprint* Blueprint, bool bStructural);

	/** 명령 줄들을 차례로. `wait 초`에서 쉬었다 이어 간다. 끝나면 `OnDone`. */
	void RunScript(const TArray<FString>& Lines, TFunction<void()> OnDone);

	/** 콘솔 명령 `Forge.*` 등록 / 해제. */
	void Register();
	void Unregister();
}
