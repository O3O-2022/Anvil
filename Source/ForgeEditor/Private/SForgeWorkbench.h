// Anvil(예전 이름 Forge) — 작업대 창(도구 ▸ Anvil).

#pragma once

#include "CoreMinimal.h"
#include "AssetRegistry/AssetData.h"
#include "ForgeBalance.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/Views/SListView.h"
#include "Widgets/Views/STableRow.h"

class IDetailsView;
class SEditableTextBox;
class SImage;
class STextBlock;
class UBlueprint;
class UEdGraphNode;
class UEdGraphPin;
struct FSlateDynamicImageBrush;

/**
 * **작업대.** 위젯 · 레벨 · 무기 수치 · 블루프린트 · 에셋 · 콘솔 여섯 탭.
 *
 * 탭마다 버튼이 하는 일은 전부 콘솔 명령(`Forge.*` · `WB.*` · `LB.*`)과 같은 함수를 부른다 — 창에서 된 일은 명령으로도 되고,
 * 명령으로 된 일은 부탁 파일로 사람 없이도 된다. 창이 따로 구현하면 셋이 갈라진다.
 */
class SForgeWorkbench : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SForgeWorkbench) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual ~SForgeWorkbench() override;

	void SetTab(int32 InTab) { Tab = InTab; }

	/**
	 * `Forge.Show <level|bp|assets> <이름|폴더>` — 탭을 그 스펙 · 블루프린트 · 폴더로 옮긴다. 콘솔에서 찾은 것을 창으로 바로 열려고
	 * (예전에는 탭을 눌러 목록을 다시 훑었다), 그리고 README 사진을 사람 없이 찍으려고.
	 */
	static bool Show(const FString& Where, const FString& What);

	/** 마지막으로 연 작업대 — `Forge.Shot`이 탭을 바꾸고 찍는 데 쓴다. */
	static TWeakPtr<SForgeWorkbench> Last;

private:
	int32 Tab = 0;
	FString LastMessage;
	bool bLastWarning = false;
	FDelegateHandle LogHandle;
};

/** 레벨: 스펙 목록 · 검사 · 짓기 · 보고서와 위에서 본 그림. */
class SForgeLevelTab : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SForgeLevelTab) {}
	SLATE_END_ARGS()
	void Construct(const FArguments& InArgs);
	/** 목록에서 그 스펙을 골라 보고서 · 그림을 띄운다 */
	bool Pick(const FString& Name);
	static TWeakPtr<SForgeLevelTab> Last;

private:
	void RefreshSpecs();
	/** 찾기 칸에 맞는 스펙만 `Specs`로 — 맵이 서른 개를 넘자 목록을 훑는 데 오래 걸렸다 */
	void ApplySpecFilter();
	void ShowSpec(const FString& Name);
	FString Selected() const;
	void LoadImage(const FString& Path);
	/** 설정의 `LevelActions` 단추 줄 */
	TSharedRef<SWidget> MakeLevelActions();

	TArray<TSharedPtr<FString>> AllSpecs;
	TArray<TSharedPtr<FString>> Specs;
	FString SpecFilter;
	TSharedPtr<SListView<TSharedPtr<FString>>> SpecList;
	/** 보고서 줄마다 한 글줄 — 경고 · 오류를 색으로(통글 하나일 때는 경고가 묻혔다) */
	TSharedPtr<class SVerticalBox> ReportBox;
	TSharedPtr<SImage> MapImage;
	TSharedPtr<FSlateDynamicImageBrush> MapBrush;
	/** 0 = 검사 그림(시야 · 엄폐), 1 = 봇 시험 판 그림(처치 지도). */
	int32 ImageKind = 0;
};

/** 무기 수치: 설정의 기반 클래스 블루프린트 × 칸. 칸을 고치면 표(텍스트)에 적는다. */
class SForgeBalanceTab : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SForgeBalanceTab) {}
	SLATE_END_ARGS()
	void Construct(const FArguments& InArgs);

private:
	void Refresh();
	void ApplyRowFilter();
	TSharedRef<ITableRow> MakeRow(TSharedPtr<FForgeBalanceRow> Row, const TSharedRef<STableViewBase>& Owner);

	TArray<FString> Columns;
	TArray<TSharedPtr<FForgeBalanceRow>> AllRows;
	TArray<TSharedPtr<FForgeBalanceRow>> Rows;
	FString RowFilter;
	TSharedPtr<SListView<TSharedPtr<FForgeBalanceRow>>> List;
	TSharedPtr<class SHeaderRow> Header;
	TSharedPtr<class SBox> ListHolder;
};

/** 블루프린트: 클래스 기본값(디테일 패널) · 노드 목록 · 핀 기본값. */
class SForgeBlueprintTab : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SForgeBlueprintTab) {}
	SLATE_END_ARGS()
	void Construct(const FArguments& InArgs);
	void Open(const FString& Name) { OpenBlueprint(Name); }
	static TWeakPtr<SForgeBlueprintTab> Last;

	struct FNodeItem
	{
		TWeakObjectPtr<UEdGraphNode> Node;
		FString Label;
	};
	struct FPinItem
	{
		UEdGraphPin* Pin = nullptr;
		FString Name;
	};

private:
	void OpenBlueprint(const FString& Name);
	void RefreshNodes();
	void ShowPins(TSharedPtr<FNodeItem> Item);

	FString BlueprintName;
	FString NodeFilter;
	TWeakObjectPtr<UBlueprint> Blueprint;
	TSharedPtr<IDetailsView> Details;
	TArray<TSharedPtr<FNodeItem>> Nodes;
	TSharedPtr<SListView<TSharedPtr<FNodeItem>>> NodeList;
	TArray<TSharedPtr<FPinItem>> Pins;
	TSharedPtr<SListView<TSharedPtr<FPinItem>>> PinList;
	TWeakObjectPtr<UEdGraphNode> SelectedNode;
};

/** 에셋: 폴더 목록 · 고른 에셋의 모든 속성 · 만들기 · 복제 · 옮기기 · 지우기. */
class SForgeAssetTab : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SForgeAssetTab) {}
	SLATE_END_ARGS()
	void Construct(const FArguments& InArgs);
	void ShowFolder(const FString& InFolder) { Folder = InFolder; Refresh(); }
	static TWeakPtr<SForgeAssetTab> Last;

private:
	void Refresh();
	FString SelectedPath() const;

	FString Folder = TEXT("/Game");
	FString ClassFilter;
	FString NameFilter;
	FString TargetPath;
	FString CreateClass = TEXT("MaterialInstanceConstant");
	TArray<TSharedPtr<FAssetData>> Assets;
	TSharedPtr<SListView<TSharedPtr<FAssetData>>> AssetList;
	TSharedPtr<IDetailsView> Details;
};

/** 콘솔: 아무 명령이나 치고, Forge · 위젯 빌더 · 레벨 빌더가 한 말을 본다. */
class SForgeConsoleTab : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SForgeConsoleTab) {}
	SLATE_END_ARGS()
	void Construct(const FArguments& InArgs);
	virtual ~SForgeConsoleTab() override;

	struct FLine
	{
		FString Text;
		bool bWarning = false;
	};

	void AddLine(const FString& Text, bool bWarning);

	/** 입력 칸에 글을 넣고 후보를 띄운다 — `Forge.ConsoleInput`(README 사진 · 움짤을 사람 없이 찍으려고) */
	void PreviewInput(const FString& Text);
	void Clear() { Lines.Reset(); RefreshShown(); }
	/** Tab을 누른 것과 같다(`Forge.ConsoleTab` — 움짤용) */
	void PressTab() { OnInputKey(FGeometry(), FKeyEvent(EKeys::Tab, FModifierKeysState(), 0, false, 0, 0)); }

	static TWeakPtr<SForgeConsoleTab> Last;

private:
	FReply OnInputKey(const FGeometry& Geometry, const FKeyEvent& Key);
	void RefreshShown();
	void UpdateSuggest(const FString& Text);
	void Submit(const FString& Text);

	TArray<TSharedPtr<FLine>> Lines;
	/** 거르기에 맞는 줄만 — 목록이 보는 것 */
	TArray<TSharedPtr<FLine>> Shown;
	FString Filter;
	/** 위 · 아래 화살표가 가리키는 기록 칸(INDEX_NONE = 새 줄) */
	int32 HistoryCursor = INDEX_NONE;
	/** 친 앞머리로 시작하는 명령 — Tab이 차례로 넣는다 */
	TArray<FString> Matches;
	int32 MatchCursor = INDEX_NONE;
	FString MatchPrefix;
	bool bCompleting = false;
	TSharedPtr<SListView<TSharedPtr<FLine>>> LineList;
	TSharedPtr<SEditableTextBox> Input;
	TArray<FString> History;
	FDelegateHandle LogHandle;
	TUniquePtr<class FForgeLogCapture> Capture;
};
