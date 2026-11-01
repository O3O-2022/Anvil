// Widget Builder — 창(GUI).

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/Views/STableRow.h"

class IDetailsView;
class ITableRow;
class STableViewBase;
class SEditableTextBox;
class UWidget;
class UWidgetBlueprint;
template <typename ItemType> class SListView;
template <typename ItemType> class STreeView;

/** 위젯 트리의 한 칸. 위젯은 컴파일할 때마다 새로 만들어지므로 약한 참조로 든다. */
struct FWBTreeNode
{
	TWeakObjectPtr<UWidget> Widget;
	TArray<TSharedPtr<FWBTreeNode>> Children;
};

/**
 * **위젯 빌더 창.**
 *
 * 왼쪽은 만들어 둔 위젯 블루프린트 목록, 가운데는 고른 것의 **위젯 트리**, 오른쪽은 고른 위젯의 **디테일 패널**이다.
 * 디테일 패널은 언리얼이 UMG 디자이너에서 쓰는 것과 같은 것이라, 그 위젯이 가진 **모든 속성**을 여기서 바로 고친다 —
 * 무엇을 칠 수 있는지 외울 필요가 없다.
 *
 * 구조를 바꾸는 일(만들기 · 배치 · 테마)은 그대로 콘솔 명령(`WB.*`)을 부른다. 같은 일을 두 번 구현하면
 * 콘솔에서는 되는데 창에서는 안 되는 일이 생긴다.
 */
class SWidgetBuilderPanel : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SWidgetBuilderPanel) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual ~SWidgetBuilderPanel() override;

private:
	// ---- 명령
	FReply RunCommand(FString Command, TArray<FString> Args);
	void RefreshList();

	// ---- 목록
	TSharedRef<ITableRow> MakeBlueprintRow(TSharedPtr<FString> Item, const TSharedRef<STableViewBase>& Owner);

	// ---- 트리
	void RebuildTree();
	void BuildNode(UWidget* Widget, TSharedPtr<FWBTreeNode>& OutNode);
	TSharedRef<ITableRow> MakeTreeRow(TSharedPtr<FWBTreeNode> Node, const TSharedRef<STableViewBase>& Owner);
	void GetChildNodes(TSharedPtr<FWBTreeNode> Node, TArray<TSharedPtr<FWBTreeNode>>& OutChildren);
	void OnTreeSelectionChanged(TSharedPtr<FWBTreeNode> Node, ESelectInfo::Type Info);
	/** 트리를 다시 만든 뒤에도 같은 위젯을 고른 채로 둔다. */
	void SelectWidgetByName(FName Name);
	UWidget* GetSelectedWidget() const;
	void ExpandAll(const TSharedPtr<FWBTreeNode>& Node);

	// ---- 디테일
	void ShowDetailsFor(UWidget* Widget);
	void OnDetailsChanged(const FPropertyChangedEvent& Event);

	// ---- 구조 바꾸기
	FReply OnAddClicked();
	FReply OnRemoveClicked();
	FReply OnWrapClicked();
	FReply OnMoveClicked(int32 Delta);

	/** 창의 칸 — 처음 값은 프로젝트 설정(Widget Builder)에서. */
	FString Prefix;
	FString Folder;
	FString Theme = TEXT("Tactical");
	FString RawCommand;
	/** `WB.Add`로 넣을 종류. 비우면 Text Block. */
	FString AddClassName = TEXT("TextBlock");
	/** 새로 넣을 위젯 이름. 비우면 종류 이름으로 짓는다. */
	FString AddName;

	TArray<TSharedPtr<FString>> Generated;
	TSharedPtr<SListView<TSharedPtr<FString>>> ListView;

	TArray<TSharedPtr<FWBTreeNode>> TreeRoots;
	TSharedPtr<STreeView<TSharedPtr<FWBTreeNode>>> TreeView;
	FName SelectedName;

	/** 고른 위젯 · 그 위젯이 앉은 칸(앵커 · 여백 · 정렬). */
	TSharedPtr<IDetailsView> WidgetDetails;
	TSharedPtr<IDetailsView> SlotDetails;

	/** 넣을 수 있는 위젯 종류(한 번만 모은다). */
	TArray<TSharedPtr<FString>> AddClassOptions;

	/** 테마 이름. 콤보 상자는 값이 아니라 **가리키는 것**만 담을 수 있어서 공유 포인터로 든다. */
	TArray<TSharedPtr<FString>> ThemeOptions;

	TArray<FString> Log;
	FDelegateHandle LogHandle;

	/** 트리를 마지막으로 만든 블루프린트. 대상이 바뀌면 다시 만든다. */
	TWeakObjectPtr<UWidgetBlueprint> ShownBlueprint;

	FText GetLogText() const;
	FText GetTargetText() const;
};
