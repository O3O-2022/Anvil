// Anvil — 창 · 메시지 언어(한국어 원문 → 영어 표).

#pragma once

#include "CoreMinimal.h"

/**
 * **원문은 한국어, 영어는 표 하나**(`Resources/Lang/en.tsv`). 공개하면서 창이 한국어뿐이라 영어로 바꿀 길이 필요했다.
 *
 * 언리얼 현지화(LOCTEXT + .locres)를 안 쓴 까닭: 창 글자 대부분이 `FString::Printf`로 짠 메시지라 수집기가 못 잡고, 표를 고칠 때마다
 * 수집 · 컴파일을 다시 돌려야 한다. 여기는 표 줄의 `%s` · `%d`가 아무 글이나 받는 틀이라 Printf로 짠 메시지도 한 줄로 옮기고, 표를 고치면
 * `Forge.Lang reload`로 바로 된다. 표에 없는 글은 한국어 그대로 나온다.
 *
 * 언어: `[Anvil] Language=en|ko|auto`(EditorPerProjectUserSettings) — auto면 에디터 언어가 한국어일 때만 한국어.
 */
struct FORGEDATA_API FForgeLang
{
	/** 영어일 때 표로 옮긴 글, 아니면 그대로 */
	static FString Tr(const FString& Korean);
	static FText Text(const FString& Korean) { return FText::FromString(Tr(Korean)); }
	static bool IsEnglish();
	/** `en` · `ko` · `auto` — 설정에 남긴다. 열린 창의 글자는 창을 다시 열어야 바뀐다 */
	static void SetLanguage(const FString& Code);
	static FString GetLanguageSetting();
	static void Reload();
};
