// Widget Builder 에디터 모듈 — WidgetBuilderEditor_*.cpp가 같이 쓰는 선언(한 파일이던 것을 주제 파일로 쪼개며 만들었다. 함수 몸은 그대로).
#pragma once

#include "AssetRegistry/AssetRegistryModule.h"
#include "Widgets/Layout/SConstraintCanvas.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "Framework/Application/SlateApplication.h"
#include "Containers/Ticker.h"
#include "UnrealClient.h"
#include "Fonts/FontMeasure.h"
#include "TimerManager.h"
#include "Misc/ScopeExit.h"
#include "Kismet/KismetRenderingLibrary.h"
#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetBlueprintGeneratedClass.h"
#include "Blueprint/WidgetTree.h"
#include "Components/BackgroundBlur.h"
#include "Components/Border.h"
#include "Styling/CoreStyle.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/SizeBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/TextureRenderTarget2D.h"
#include "ImageUtils.h"
#include "Slate/WidgetRenderer.h"
#include "Components/EditableTextBox.h"
#include "Components/Image.h"
#include "Components/HorizontalBox.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/PanelSlot.h"
#include "Components/PanelWidget.h"
#include "Components/ProgressBar.h"
#include "Components/SlateWrapperTypes.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/ScrollBox.h"
#include "Settings/LevelEditorPlaySettings.h"
#include "Components/Spacer.h"
#include "Components/SafeZone.h"
#include "Components/ScaleBox.h"
#include "Components/SizeBox.h"
#include "Components/VerticalBoxSlot.h"
#include "EdGraph/EdGraph.h"
#include "EdGraphSchema_K2.h"
#include "EdGraphSchema_K2_Actions.h"
#include "Editor.h"
#include "Engine/DeveloperSettings.h"
#include "Engine/Font.h"
#include "Fonts/CompositeFont.h"
#include "FileHelpers.h"
#include "HAL/IConsoleManager.h"
#include "K2Node_CallFunction.h"
#include "K2Node_ComponentBoundEvent.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Layout/Margin.h"
#include "Engine/Texture2D.h"
#include "Misc/ConfigCacheIni.h"
#include "WidgetBuilderSettings.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Modules/ModuleManager.h"
#include "ScopedTransaction.h"
#include "Styling/SlateBrush.h"
#include "Styling/SlateColor.h"
#include "Styling/SlateTypes.h"
#include "Subsystems/AssetEditorSubsystem.h"
#include "UObject/Package.h"
#include "UObject/UObjectIterator.h"
#include "WidgetBlueprint.h"
#include "Widgets/Layout/Anchors.h"
#include "SWidgetBuilderPanel.h"
#include "WidgetBuilderApi.h"
#include "Framework/Docking/TabManager.h"
#include "ToolMenus.h"
#include "Widgets/Docking/SDockTab.h"
#include "WorkspaceMenuStructure.h"
#include "WorkspaceMenuStructureModule.h"
#include "Misc/ScopedSlowTask.h"
#include "ForgeLayoutRules.h"
#include "Misc/ScopedSlowTask.h"
// 명세 한 줄 · 칸 값 규칙 — 떠 있는 미리보기(ForgeUILive)와 같은 함수(한쪽만 고쳐 어긋나지 않게)
#include "ForgeLayoutRules.h"

DEFINE_LOG_CATEGORY_STATIC(LogWidgetBuilder, Log, All);

namespace WB
{

	/**
	 * **UI 글꼴.** 엔진 기본 글꼴(Roboto)에는 한글이 없어서 게임 화면에서 네모로 나온다. 그래서 Roboto(기본) + DroidSansFallback(한글 · CJK)을
	 * 합친 글꼴 애셋을 한 번 만들어 두고, 자동으로 만드는 모든 글자가 이것을 쓴다.
	 */
	// ======================================================================== 테마(색 · 글꼴 · 모양)

	/**
	 * **UI 테마.** 위젯마다 색을 손으로 지정하면 나중에 분위기를 바꿀 때 전부 다시 만져야 한다. 그래서 색 · 글자 크기 · 곡률을 여기 한 곳에 모으고,
	 * 자동 배치는 "무슨 역할인지"(`WBStyle`)만 보고 이 표에서 값을 꺼내 쓴다.
	 */
	struct FWBTheme
	{
		FString Name = TEXT("Tactical");
		FLinearColor Primary   = FLinearColor(0.16f, 0.62f, 0.95f);   // 주 색(강조 · 확인 버튼)
		FLinearColor Secondary = FLinearColor(0.35f, 0.40f, 0.48f);   // 보조(보통 버튼)
		FLinearColor Background= FLinearColor(0.02f, 0.03f, 0.05f, 0.92f); // 창 바탕
		FLinearColor Surface   = FLinearColor(1.f, 1.f, 1.f, 0.06f);  // 카드 · 줄 바탕
		FLinearColor Danger    = FLinearColor(0.85f, 0.18f, 0.18f);
		FLinearColor Warning   = FLinearColor(0.95f, 0.70f, 0.18f);
		FLinearColor Text      = FLinearColor(0.94f, 0.95f, 0.97f);
		FLinearColor TextDim   = FLinearColor(0.64f, 0.68f, 0.74f);
		FLinearColor Line      = FLinearColor(1.f, 1.f, 1.f, 0.14f);  // 구분선 · 테두리
		float Radius = 8.f;      // 모서리 곡률
		float Blur = 12.f;       // 창 뒤 흐림
		int32 HeaderSize = 24;   // 제목
		int32 BodySize = 18;     // 본문
		int32 NumberSize = 30;   // 숫자(탄약 · 티켓처럼 멀리서 읽는 것)
		bool bTextOutline = true;
	};

	/** 자동 배치가 쓰는 틀. 항목은 `Body`, 버튼은 `Buttons`, 화면 나눔(`Screen`)은 `Regions`. */
	struct FAutoFrame
	{
		UPanelWidget* Body = nullptr;
		UPanelWidget* Buttons = nullptr;
		TMap<FString, UPanelWidget*> Regions;
	};

	/** 틀에 쓰는 이름 없는 위젯(변수 아님, 이름은 겹치지 않게). */
	template <typename WidgetType>
	WidgetType* NewFramePart(UWidgetTree* Tree, const TCHAR* Name)
	{
		const FName WidgetName(Name);
		FName UseName = WidgetName;

		// **이름을 그대로 써야 한다.**
		//
		// 고유한 이름(`AutoLayout_0`)을 붙이면 다음에 `FindFrame`이 `AutoLayout`을 못 찾고, 그때마다 "틀이 없구나" 하고
		// **틀을 통째로 새로 만들어 같은 자리에 붙인다.** 화면에서 UI가 겹쳐 보이던 것이 전부 이것이었다.
		if (Tree->FindWidget(WidgetName))
		{
			// 트리에 살아 있는 같은 이름이 있다. 여기까지 왔다는 것은 틀을 새로 짜는 중이라는 뜻이지만,
			// 살아 있는 위젯을 건드리면 트리가 깨지므로 이번만 다른 이름을 쓴다.
			UseName = MakeUniqueObjectName(Tree, WidgetType::StaticClass(), WidgetName);
		}
		else if (UObject* Leftover = StaticFindObjectFast(UObject::StaticClass(), Tree, WidgetName))
		{
			// 트리에서 떨어져 나간 찌꺼기(지운 위젯). 같은 이름으로 만들면 엔진이 멈추므로 옮겨 둔다.
			Leftover->Rename(*MakeUniqueObjectName(GetTransientPackage(), Leftover->GetClass(), WidgetName).ToString(),
			                 GetTransientPackage(), REN_DontCreateRedirectors | REN_DoNotDirty);
		}

		WidgetType* Widget = Tree->ConstructWidget<WidgetType>(WidgetType::StaticClass(), UseName);
		Widget->SetFlags(RF_Transactional);
		Widget->bIsVariable = false;
		return Widget;
	}

	// ======================================================================== 레이아웃 명세

	/**
	 * **화면을 규칙으로 추측하지 않고 그대로 적는다.**
	 *
	 * 자동 배치(`WBRow` · `WBSlot` 같은 힌트)는 "무엇이 있는지"만 알고 짜므로, 나온 결과는 디자인이 아니라 규칙의 결과다.
	 * 그래서 화면마다 **레이아웃 파일**을 둔다 — `Config/UI/<부모 클래스 이름>.layout`. 파일이 있으면 그대로 조립하고,
	 * 없으면 예전처럼 힌트로 짠다.
	 *
	 * ```
	 * Canvas
	 *   Border @TopCenter pos(0,12) align(0.5,0) size(880,0) style=Card pad(14,8)
	 *     HBox gap(10)
	 *       OurTicketText  style=Number width(64)
	 *       OurTicketBar   fill height(10)
	 *       TimeText       style=Header width(96)
	 * ```
	 *
	 * - 들여쓰기가 곧 트리다(공백 2칸 또는 탭)
	 * - 줄의 첫 낱말이 **부모 C++이 받는 이름**이면 그 위젯을, 아니면 종류 이름으로 새 위젯을 만든다
	 * - `#`로 시작하는 줄과 빈 줄은 건너뛴다
	 */
	using FWBLayoutLine = ForgeLayout::FLine;

	// ================================================================ 이미지 한 벌 입히기

	/**
	 * **어느 그림이 어디에 붙는지.** 파일 이름으로 정한다.
	 *
	 * 에셋 팩마다 이름이 제각각이라(`btn_normal` · `Button_Up` · `panel_9slice`) 한 낱말만 보면
	 * 거의 안 맞는다. 자리마다 흔한 이름을 여럿 적어 두고 **먼저 맞는 것**을 쓴다.
	 *
	 * 순서가 중요하다 — `bar_bg`는 `bar`보다 먼저 봐야 한다. 안 그러면 막대 바탕이 채움으로 들어간다.
	 */
	struct FWBSkinRole
	{
		const TCHAR* Property;
		const TCHAR* Words;
		bool bHorizontal;
	};

	/**
	 * **게임을 띄워 놓고 진짜 화면을 찍는다.** `WB.ShotPie [이름표]`
	 *
	 * 오프스크린으로 위젯만 그리는 길(`WB.ShotAll`)은 판 · 선 · 띠는 찍는데 **글리프를 못 찍는다.**
	 * 위젯 값은 전부 정상이고(크기 · 색 · 글 내용) 글꼴도 정상인데 글자만 빠진다 — 여섯 가지를
	 * 시도했고 전부 무효였다(불투명 배경 · 아틀라스 플러시 · 3회 그리기 · 슬레이트 틱 ·
	 * 테마 선적용 · 글리프 예열).
	 *
	 * 그래서 렌더러를 흉내 내는 대신 **게임이 쓰는 그 경로**를 쓴다. PIE를 띄우고, 창을 하나씩
	 * 화면에 올리고, 뷰포트를 통째로 찍는다. 느리지만 **화면에 보이는 것이 곧 사진**이라
	 * 글자가 넘치는지 · 겹치는지 · 잘리는지까지 전부 나온다.
	 *
	 * 프레임을 넘겨 가며 해야 한다 — 창을 올린 그 프레임에는 아직 안 그려져 있고, 스크린샷도
	 * 프레임 끝에 찍힌다. 그래서 틱을 타고 한 장씩 진행한다.
	 */
	struct FWBPieShot
	{
		TArray<TWeakObjectPtr<UWidgetBlueprint>> Todo;
		TWeakObjectPtr<UUserWidget> Live;
		FString Prefix;
		int32 Index = INDEX_NONE;
		int32 Wait = 0;
		int32 Phase = 0;   // 0 대기 → 1 올림 → 2 찍는 중
		/**
		 * **다 찍고 에디터를 닫을지.** `WB.ShotPie <이름표> quit`
		 *
		 * 자동으로 찍을 때는 부르는 쪽(시작 스크립트)이 명령을 걸자마자 다음 줄로 넘어간다.
		 * 거기서 `quit`을 걸면 **아직 한 장도 안 찍혔는데** 문을 닫는 꼴이다. 그래서 닫는 일은
		 * 다 찍은 쪽이 한다 — 언제 끝나는지는 여기만 안다.
		 */
		bool bQuitWhenDone = false;
		FTSTicker::FDelegateHandle Ticker;
	};

	extern TWeakObjectPtr<UWidgetBlueprint> GCurrent;
	extern FWBTheme GTheme;
	extern TArray<UWidget*> OrphanedByRootSwap;

	FString DefaultFolder();
	void Say(const FString& Message);
	void Warn(const FString& Message);
	FString ResolvePrefix(const FString& Arg);
	TArray<FString> Tokenize(const TArray<FString>& Args);
	FString JoinFrom(const TArray<FString>& Tokens, int32 Start);
	IAssetRegistry& Registry();
	UWidgetBlueprint* FindWidgetBlueprint(const FString& NameOrPath);
	UWidgetBlueprint* Current(bool bWarn = true);
	UClass* ResolveClass(const FString& In, UClass* Base);
	UClass* FindWidgetBlueprintClassFor(UClass* Base);
	void Touch(UWidgetBlueprint* Blueprint, bool bStructural);
	TArray<FObjectProperty*> BindProperties(UClass* Parent);
	FString Pretty(const FString& Name);
	FString Meta(const FProperty* Property, const TCHAR* Key);
	FString Meta(const UClass* Class, const TCHAR* Key);
	UClass* PickConcreteClass(UClass* Declared, const FString& Name, const FString& ClassHint = FString());
	bool BuiltInTheme(const FString& Name, FWBTheme& Out);
	void SaveThemeChoice();
	void LoadThemeChoice();
	FSlateBrush RoundedBrush(const FLinearColor& Color, float Radius = -1.f, const FLinearColor& Outline = FLinearColor(0.f, 0.f, 0.f, 0.f), float OutlineWidth = 0.f);
	UFont* EnsureUiFont(const FString& Folder);
	FSlateFontInfo UiFontInfo(int32 Size, bool bBold);
	int32 ApplyUiFont(UWidgetBlueprint* Blueprint);
	void StyleText(UTextBlock* Text, const FString& Role);
	void StyleButton(UButton* Button, const FString& Kind);
	void StyleBar(UProgressBar* Bar, const FString& Kind);
	void StyleBorder(UBorder* Border, const FString& Kind);
	UTexture2D* FindIcon(const FString& WidgetName);
	bool ApplyStyle(UWidget* Widget, const FString& StyleName);
	void ApplyStyleHints(UWidget* Widget, const FProperty* Prop);
	int32 Restyle(UWidgetBlueprint* Blueprint);
	void Decorate(UWidgetTree* Tree, UWidget* Widget, const FString& Name);
	UWidget* ConstructNamed(UWidgetBlueprint* Blueprint, UClass* Class, const FString& Name);
	UPanelWidget* DefaultHost(UWidgetBlueprint* Blueprint);
	bool Attach(UPanelWidget* Parent, UWidget* Widget, int32 Index);
	void ApplyPlacement(UWidget* Widget, const FString& AnchorText, const FString& PosText, const FString& SizeText, const FString& AlignText);
	FString ShortName(const UClass* Class);
	int32 FillPanel(UWidgetBlueprint* Blueprint, UPanelWidget* Panel, const FString& ClassList);
	void Discard(UWidgetTree* Tree, UWidget* Widget);
	bool FindEnumValue(const UEnum* Enum, const FString& In, int64& Out);
	TArray<float> Numbers(const FString& In);
	bool HexColor(const FString& In, FLinearColor& Out);
	bool AnchorPreset(const FString& In, FAnchors& Out);
	UObject* FindAsset(const FString& In, UClass* Class);
	bool SetValue(FProperty* Property, void* Ptr, const FString& Value, FString& OutError);
	bool SetByPath(UStruct* Struct, void* Container, const FString& Path, const FString& Value, FString& OutError);
	UWidgetBlueprint* Create(const FString& NameOrPath, UClass* Parent, const FString& Folder);
	void AddToBox(UPanelWidget* Box, UWidget* Child, bool bFill, const FMargin& Padding = FMargin(0.f, 4.f));
	UClass* PickRootClass(UClass* Parent);
	float BlurStrength(const UClass* Parent);
	FAutoFrame BuildFrame(UWidgetBlueprint* Blueprint, UPanelWidget* RootPanel, UClass* Parent);
	void PlaceField(UWidgetBlueprint* Blueprint, FAutoFrame& Frame, FObjectProperty* Prop, UWidget* Widget);
	UPanelWidget* MakeButtonContent(UWidgetTree* Tree, UButton* Button);
	UTextBlock* FindLabelIn(UWidget* Widget);
	FText LocalizableText(const UWidget* Widget, const FString& Literal);
	void SetButtonLabel(UButton* Button, const FString& Label);
	bool PlaceBound(UWidgetBlueprint* Blueprint, FAutoFrame& Frame, UPanelWidget* RootPanel, FObjectProperty* Prop, UWidget* Widget, const TArray<TPair<FObjectProperty*, UWidget*>>& Pending);
	FAutoFrame FindFrame(UWidgetTree* Tree);
	int32 RemoveDuplicateFrames(UWidgetTree* Tree, UPanelWidget* RootPanel);
	int32 Scaffold(UWidgetBlueprint* Blueprint, bool bQuiet = false, bool bSpecLaidOut = false);
	void PrintTree(const UWidget* Widget, int32 Depth, const TSet<FName>& BindNames);
	void Info(UWidgetBlueprint* Blueprint);
	bool BindEvent(UWidgetBlueprint* Blueprint, const FString& WidgetName, const FString& EventName, const FString& FunctionName);
	void CollectGeneratedAssets(const FString& Prefix, TArray<TPair<UClass*, FAssetData>>& Out);
	void CollectGenerated(const FString& Prefix, TMap<UClass*, UWidgetBlueprint*>& Out);
	int32 CheckOne(UWidgetBlueprint* Blueprint, TArray<FString>& OutProblems);
	void WhyEmpty(const FString& Prefix);
	void CheckAll(const FString& Prefix);
	bool ParseLayoutLine(const FString& Raw, FWBLayoutLine& Out);
	FString LiteralName(const FWBLayoutLine& Line);
	UClass* LayoutClassFor(const FString& Token);
	FString FindLayoutFile(const UClass* Parent);
	void ApplyLayoutOptions(UWidget* Widget, const FWBLayoutLine& Line, bool bOuter = true);
	UWidget* WrapLayoutSize(UWidgetTree* Tree, UWidget* Widget, const FWBLayoutLine& Line);
	int32 ApplyLayoutFile(UWidgetBlueprint* Blueprint, const FString& FilePath, TArray<FString>& OutProblems);
	void LayoutAll(const FString& Prefix);
	void LinkAndSave(const TMap<UClass*, UWidgetBlueprint*>& Made, const TCHAR* Title);
	void AutoAll(const FString& Prefix, const FString& Folder);
	void AutoUpdateAll(const FString& Prefix);
	int32 Relayout(UWidgetBlueprint* Blueprint, bool bQuiet = false);
	FString ShotOne(UWidgetBlueprint* Blueprint, FVector2D Size);
	const FWBSkinRole* SkinRoles(int32& OutCount);
	int32 SkinNameScore(const FString& AssetName, const TCHAR* Words);
	void Skin(const TArray<FString>& Args);
	void TextWhy(const TArray<FString>& Args);
	void EndPieShot();
	void PlaceForShot(UUserWidget* Widget, UWidgetBlueprint* Blueprint);
	bool TickPieShot(float);
	void ShotPie(const TArray<FString>& Args);
	void Shot(const TArray<FString>& Args);
	void ShotAll(const FString& Prefix, FVector2D Size);
	void DumpOne(UWidgetBlueprint* Blueprint, UClass* Parent, FString& Out);
	void Dump(const FString& Prefix);
	void RelayoutAll(const FString& Prefix);
	void ApplyTheme(const FString& ThemeName, const FString& Prefix);
	UPanelWidget* ParentPanelFor(UWidgetBlueprint* Blueprint, const FString& ParentName);
	void Help();
	void Run(const FString& Command, const TArray<FString>& RawArgs);
	void Register();
	void Unregister();
	void OpenBuilderWindow();
}
