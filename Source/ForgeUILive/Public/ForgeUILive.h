// Forge UI Live — `.layout` 명세를 저장하면 **떠 있는 게임의 그 위젯이 0.1초 안에 다시 짜인다**(엔진 · WBP 다시 만들기 없이).
//
// 개발 전용 모듈(`DeveloperTool` — Test · Shipping에는 안 들어간다). 쓰는 법은 README "UI Live":
//   콘솔  `Forge.UILive open <WBP> [live] [raw] | close | reload | shot [이름] | res WxH | list | <아무 콘솔 명령>`
//   명령줄 `-ForgeUILive=<폴더>` — `forge.py uilive`가 그 폴더에 명령 파일을 넣고 답(`ack_*.txt` · `events.txt`)을 읽는다
//
// 게임마다 다른 것(미리보기 내용 채우기 · 테마 다시 칠하기 · 그림 `style=`)은 이 모듈이 모른다 — 게임이 `FForgeUILive::Hooks()`에 건다.
// 게임 모듈은 이 모듈에 `if (Target.bBuildDeveloperTools)`로만 기대고, 거는 코드는 `#if WITH_FORGE_UILIVE` 안에 둔다(쉽핑 링크가 깨지지 않게).

#pragma once

#include "CoreMinimal.h"
#include "ForgeLayoutRules.h"

class UUserWidget;
class UWidget;

/** 게임이 거는 갈고리. 다 비어 있어도 돈다(그때는 WBP 기본값 그대로 보인다) */
struct FORGEUILIVE_API FForgeUILiveHooks
{
	/** 이 명령이 연 창에 미리보기 내용을 채운다(가짜 이름 · 숫자 · 목록 줄). 저장마다 새 인스턴스에 다시 불린다 */
	TFunction<void(UUserWidget*)> FillPreview;

	/** 명세를 입힌 뒤 — 게임 테마가 이름(`L_<style>`)으로 다시 칠할 때. 열 때 · 저장마다 */
	TFunction<void(UUserWidget*)> AfterApply;

	/** 명세 줄의 `style=`을 이 위젯에 입힌다(글자 · 단추 · 그림). 비면 `style=`은 이름(`L_<style>`)에만 실린다 */
	TFunction<void(UWidget*, const FString& /*Style*/)> ApplyStyle;

	/** 이름만 준 WBP(`WBP_X`)를 먼저 찾아볼 폴더(`/Game/UI`). 못 찾으면 애셋 목록 전체에서 이름으로 찾는다 */
	TArray<FString> WidgetFolders;

	/** 명세 폴더. 비면 `<Project>/Config/UI`(Widget Builder와 같은 자리) */
	FString LayoutDir;
};

class FORGEUILIVE_API FForgeUILive
{
public:
	static FForgeUILiveHooks& Hooks();

	/** 콘솔 · 명령 파일 한 줄 */
	static void RunCommand(const FString& Line);

	/** 명령 파일 폴더로 감시를 시작한다(`-ForgeUILive=<폴더>`와 같다 — 게임이 제 명령줄 이름을 따로 받을 때) */
	static void StartCommandDir(const FString& Dir);

	/** 떠 있는 위젯 인스턴스의 트리에 명세 글을 입힌다. 돌려줌: 놓인 줄 수(-1 = 못 입힘) */
	static int32 ApplyLayoutText(UUserWidget* Widget, const FString& LayoutText, TArray<FString>& OutProblems);
};
