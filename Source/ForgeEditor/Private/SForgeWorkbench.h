// Forge — 작업대 창(도구 ▸ Forge).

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

private:
	void RefreshSpecs();
	void ShowSpec(const FString& Name);
	FString Selected() const;
	void LoadImage(const FString& Path);
	/** 설정의 `LevelActions` 단추 줄 */
	TSharedRef<SWidget> MakeLevelActions();

	TArray<TSharedPtr<FString>> Specs;
	TSharedPtr<SListView<TSharedPtr<FString>>> SpecList;
	TSharedPtr<STextBlock> ReportText;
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
	TSharedRef<ITableRow> MakeRow(TSharedPtr<FForgeBalanceRow> Row, const TSharedRef<STableViewBase>& Owner);

	TArray<FString> Columns;
	TArray<TSharedPtr<FForgeBalanceRow>> Rows;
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

private:
	TArray<TSharedPtr<FLine>> Lines;
	TSharedPtr<SListView<TSharedPtr<FLine>>> LineList;
	TSharedPtr<SEditableTextBox> Input;
	TArray<FString> History;
	FDelegateHandle LogHandle;
	TUniquePtr<class FForgeLogCapture> Capture;
};
