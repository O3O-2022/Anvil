// Forge — `.layout` 명세 한 줄의 규칙(뜯기 · 칸 값). **굽는 쪽(WidgetBuilderEditor `ApplyLayoutFile`)과 떠 있는 미리보기(ForgeUILive)가 같이 쓴다.**
//
// 왜 한 곳에: 예전에는 게임 쪽 미리보기가 에디터 규칙을 베껴 썼다 — "한쪽을 고치면 다른 쪽도"라고 적어 두는 수밖에 없었고, 어긋나면 미리보기와
// 구운 WBP가 달라 미리보기를 믿을 수 없게 된다. 이 파일의 함수가 칸(Canvas · VBox · HBox · Overlay) 값의 유일한 출처다.
// 글자 · 색(`style=` · `text=`)은 여기 없다 — 에디터는 테마와 번역 키를 입히고, 미리보기는 게임 훅에 맡긴다.

#pragma once

#include "CoreMinimal.h"
#include "Layout/Margin.h"
#include "Widgets/Layout/Anchors.h"

class UCanvasPanelSlot;
class UPanelSlot;
class UWidget;

namespace ForgeLayout
{
	/** 명세 한 줄 — `Name @Anchor pos(0,12) style=Card fill` */
	struct FLine
	{
		int32 Indent = 0;
		/** 부모 C++이 받는 이름 또는 종류 이름(`VBox` · `Text` · 클래스) */
		FString Token;
		/** pos · size · style · text · pad … (`@Anchor`는 `anchor`) */
		TMap<FString, FString> Options;
		/** fill · scroll · hidden · center … (소문자) */
		TSet<FString> Flags;
	};

	/** 한 줄을 뜯는다. 빈 줄 · `#` 줄이면 false. 들여쓰기 공백 2칸(탭 = 2칸)이 한 깊이 */
	FORGEUILIVE_API bool ParseLine(const FString& Raw, FLine& Out);

	/** `1,2,3` → 숫자들. 하나라도 숫자가 아니면 빈 배열 */
	FORGEUILIVE_API TArray<float> Numbers(const FString& In);

	/** `pad(a)` · `pad(x,y)` · `pad(l,t,r,b)` */
	FORGEUILIVE_API FMargin MarginFrom(const FString& In);

	/** `TopLeft` · `Center` · `TopFill` · `Fill` … */
	FORGEUILIVE_API bool AnchorPreset(const FString& In, FAnchors& Out);

	/** 캔버스 칸의 앵커 · 자리 · 크기 · 정렬. 채우는 축은 여백, 한 점인 축은 자리 · 크기(아래 cpp에 까닭) */
	FORGEUILIVE_API void ApplyCanvasPlacement(UCanvasPanelSlot* Slot, const FString& AnchorText, const FString& PosText, const FString& SizeText, const FString& AlignText);

	/** 패널에 막 붙인 칸의 기본값 — 명세가 안 적은 칸이 굽는 쪽과 미리보기에서 같게(캔버스는 내용 크기 · 세로 상자는 위아래 4) */
	FORGEUILIVE_API void ApplyAttachDefaults(UPanelSlot* Slot, int32 ChildCountAfterAdd);

	/**
	 * 그 위젯이 앉은 칸에 명세 값을 넣는다(캔버스 배치 · 상자 여백 · 채움 · 정렬 · 겹침 · margin).
	 * @param bOuter  부모 칸에 직접 앉은 위젯인가(크기 상자로 감싼 안쪽이면 false — 거기에 앵커 경고를 띄우면 헛말이다)
	 * @param Problems 조용히 무시되는 지정(캔버스가 아닌데 `@앵커`)을 여기에 적는다
	 */
	FORGEUILIVE_API void ApplySlotRules(UWidget* Widget, const FLine& Line, bool bOuter, TArray<FString>& Problems);

	/** 명세가 만든 위젯의 이름 바탕 — `L_<style>` 또는 `L_<종류>`. 게임 테마가 이름으로 역할을 짐작하므로 굽는 쪽과 같아야 한다 */
	FORGEUILIVE_API FString LiteralBaseName(const FLine& Line);
}
