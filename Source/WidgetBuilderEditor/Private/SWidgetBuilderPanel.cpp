// Widget Builder — 창(GUI).

#include "SWidgetBuilderPanel.h"
#include "ForgeLang.h"
#include "WidgetBuilderPanel.h"

#include "WidgetBuilderApi.h"
#include "WidgetBuilderSettings.h"

#include "Blueprint/WidgetTree.h"
#include "Components/PanelWidget.h"
#include "Components/Widget.h"
#include "IDetailsView.h"
#include "Modules/ModuleManager.h"
#include "PropertyEditorModule.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SComboBox.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Input/SSearchBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SExpandableArea.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SSeparator.h"
#include "Widgets/Layout/SSplitter.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Views/SListView.h"
#include "Widgets/Views/STreeView.h"
#include "WidgetBlueprint.h"

#define LOCTEXT_NAMESPACE "WidgetBuilderPanel"

namespace
{
	FSlateFontInfo TitleFont() { return FCoreStyle::GetDefaultFontStyle("Bold", 11); }
	FSlateFontInfo BodyFont() { return FCoreStyle::GetDefaultFontStyle("Regular", 10); }
}

void SWidgetBuilderPanel::Construct(const FArguments& InArgs)
{
	Theme = WBApi::CurrentThemeName();
	Prefix = GetDefault<UWidgetBuilderSettings>()->DefaultPrefix;
	Folder = GetDefault<UWidgetBuilderSettings>()->DefaultFolder;

	// 빌더가 찍는 말을 그대로 받아 아래 로그 칸에 쌓는다. 출력 로그를 따로 열어 두지 않아도 되게.
	LogHandle = WBApi::OnLog().AddLambda([this](const FString& Message, bool bWarning)
	{
		Log.Add(bWarning ? TEXT("⚠ ") + Message : Message);
		// 오래된 줄은 버린다. 창 하나가 세션 내내 메모리를 물고 있을 이유가 없다.
		if (Log.Num() > 200)
		{
			Log.RemoveAt(0, Log.Num() - 200, EAllowShrinking::No);
		}
	});

	for (const TCHAR* Name : { TEXT("Tactical"), TEXT("Field"), TEXT("SciFiDark"), TEXT("ModernLight") })
	{
		ThemeOptions.Add(MakeShared<FString>(Name));
	}
	// 넣을 수 있는 위젯 종류. 엔진 · 플러그인 · 이 프로젝트의 위젯 블루프린트까지 전부 들어온다.
	for (const UClass* Class : WBApi::GetAddableWidgetClasses())
	{
		AddClassOptions.Add(MakeShared<FString>(Class->GetName()));
	}

	// ---- 디테일 패널 둘: 위젯 자신과 그 위젯이 앉은 칸
	FPropertyEditorModule& PropertyEditor = FModuleManager::LoadModuleChecked<FPropertyEditorModule>(TEXT("PropertyEditor"));
	FDetailsViewArgs Args;
	Args.bAllowSearch = true;
	Args.bHideSelectionTip = true;
	Args.bShowOptions = true;
	Args.NameAreaSettings = FDetailsViewArgs::HideNameArea;
	WidgetDetails = PropertyEditor.CreateDetailView(Args);
	WidgetDetails->OnFinishedChangingProperties().AddSP(this, &SWidgetBuilderPanel::OnDetailsChanged);

	FDetailsViewArgs SlotArgs = Args;
	SlotArgs.bAllowSearch = false;
	SlotDetails = PropertyEditor.CreateDetailView(SlotArgs);
	SlotDetails->OnFinishedChangingProperties().AddSP(this, &SWidgetBuilderPanel::OnDetailsChanged);

	auto MakeButton = [this](const FText& Label, const FText& Tip, FString Command, TArray<FString> CommandArgs)
	{
		return SNew(SButton)
			.ToolTipText(Tip)
			.OnClicked_Lambda([this, Command, CommandArgs]() { return RunCommand(Command, CommandArgs); })
			.Content()
			[
				SNew(STextBlock).Font(BodyFont()).Text(Label).Margin(FMargin(6.f, 3.f))
			];
	};

	ChildSlot
	[
		SNew(SVerticalBox)

		// ================================================ 위: 전체에 하는 일
		+ SVerticalBox::Slot().AutoHeight().Padding(6.f, 6.f, 6.f, 2.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 4.f, 0.f)
			[
				SNew(STextBlock).Font(TitleFont()).Text(FForgeLang::Text(TEXT("접두어")))
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(SBox).WidthOverride(60.f)
				[
					SNew(SEditableTextBox)
					.Text_Lambda([this]() { return FText::FromString(Prefix); })
					.OnTextCommitted_Lambda([this](const FText& New, ETextCommit::Type) { Prefix = New.ToString().TrimStartAndEnd(); RefreshList(); })
					.ToolTipText(FForgeLang::Text(TEXT("이 접두어로 시작하는 C++ 위젯 부모만 다룬다(CBHealthWidget → CB).")))
				]
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(10.f, 0.f, 4.f, 0.f)
			[
				SNew(STextBlock).Font(TitleFont()).Text(FForgeLang::Text(TEXT("폴더")))
			]
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
			[
				SNew(SEditableTextBox)
				.Text_Lambda([this]() { return FText::FromString(Folder); })
				.OnTextCommitted_Lambda([this](const FText& New, ETextCommit::Type) { Folder = New.ToString().TrimStartAndEnd(); })
			]
		]

		+ SVerticalBox::Slot().AutoHeight().Padding(6.f, 2.f)
		[
			SNew(SWrapBox).UseAllottedSize(true)
			+ SWrapBox::Slot().Padding(0.f, 0.f, 4.f, 3.f)
			[
				MakeButton(FForgeLang::Text(TEXT("전부 만들기")),
					FForgeLang::Text(TEXT("WB.AutoAll — C++ 위젯 부모 전부를 위젯 블루프린트로 만들고 배치 · 연결 · 저장. 이미 있는 것은 덮지 않는다.")),
					TEXT("AutoAll"), { Prefix, Folder })
			]
			+ SWrapBox::Slot().Padding(0.f, 0.f, 4.f, 3.f)
			[
				MakeButton(FForgeLang::Text(TEXT("C++ 반영")),
					FForgeLang::Text(TEXT("WB.AutoUpdateAll — 새로 생긴 칸만 넣는다. 디자이너에서 손댄 배치는 그대로.")),
					TEXT("AutoUpdateAll"), { Prefix })
			]
			+ SWrapBox::Slot().Padding(0.f, 0.f, 4.f, 3.f)
			[
				MakeButton(FForgeLang::Text(TEXT("배치 다시")),
					FForgeLang::Text(TEXT("WB.RelayoutAll — 틀을 새로 짠다. **디자이너에서 손본 위치 · 크기는 사라진다.**")),
					TEXT("RelayoutAll"), { Prefix })
			]
			+ SWrapBox::Slot().Padding(0.f, 0.f, 4.f, 3.f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(SBox).WidthOverride(110.f)
					[
						SNew(SComboBox<TSharedPtr<FString>>)
						.OptionsSource(&ThemeOptions)
						.OnGenerateWidget_Lambda([](TSharedPtr<FString> Name)
						{
							return SNew(STextBlock).Font(BodyFont()).Text(Name.IsValid() ? FText::FromString(*Name) : FText::GetEmpty());
						})
						.OnSelectionChanged_Lambda([this](TSharedPtr<FString> Name, ESelectInfo::Type)
						{
							if (Name.IsValid())
							{
								Theme = *Name;
							}
						})
						.Content()
						[
							SNew(STextBlock).Font(BodyFont()).Text_Lambda([this]() { return FText::FromString(Theme); })
						]
					]
				]
				+ SHorizontalBox::Slot().AutoWidth().Padding(3.f, 0.f, 0.f, 0.f)
				[
					SNew(SButton)
					.ToolTipText(FForgeLang::Text(TEXT("WB.ApplyTheme — 고른 테마를 이미 만든 위젯 전부에 다시 입힌다.")))
					.OnClicked_Lambda([this]() { return RunCommand(TEXT("ApplyTheme"), { Theme, Prefix }); })
					.Content()
					[
						SNew(STextBlock).Font(BodyFont()).Text(FForgeLang::Text(TEXT("테마"))).Margin(FMargin(6.f, 3.f))
					]
				]
			]
			+ SWrapBox::Slot().Padding(0.f, 0.f, 4.f, 3.f)
			[
				MakeButton(FForgeLang::Text(TEXT("컴파일")), LOCTEXT("CompileTip", "WB.Compile"), TEXT("Compile"), {})
			]
			+ SWrapBox::Slot().Padding(0.f, 0.f, 4.f, 3.f)
			[
				MakeButton(FForgeLang::Text(TEXT("저장")), LOCTEXT("SaveTip", "WB.Save"), TEXT("Save"), {})
			]
		]

		+ SVerticalBox::Slot().AutoHeight().Padding(6.f, 3.f)
		[
			SNew(SSeparator)
		]

		// ================================================ 가운데: 목록 | 트리 | 디테일
		+ SVerticalBox::Slot().FillHeight(1.f).Padding(6.f, 0.f)
		[
			SNew(SSplitter)

			// ---- 위젯 블루프린트 목록
			+ SSplitter::Slot().Value(0.22f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 2.f)
				[
					SNew(STextBlock).Font(TitleFont()).Text(FForgeLang::Text(TEXT("위젯 블루프린트")))
				]
				+ SVerticalBox::Slot().FillHeight(1.f)
				[
					SNew(SBorder).Padding(2.f)
					[
						SAssignNew(ListView, SListView<TSharedPtr<FString>>)
						.ListItemsSource(&Generated)
						.OnGenerateRow(this, &SWidgetBuilderPanel::MakeBlueprintRow)
						.SelectionMode(ESelectionMode::Single)
						.OnSelectionChanged_Lambda([this](TSharedPtr<FString> Item, ESelectInfo::Type Info)
						{
							// 목록에서 고르는 것이 곧 `WB.Use`다. 창과 콘솔이 같은 대상을 본다.
							if (Item.IsValid() && Info != ESelectInfo::Direct)
							{
								WBApi::Run(TEXT("Use"), { *Item });
								RebuildTree();
							}
						})
					]
				]
			]

			// ---- 위젯 트리
			+ SSplitter::Slot().Value(0.30f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 2.f)
				[
					SNew(STextBlock).Font(TitleFont()).Text(this, &SWidgetBuilderPanel::GetTargetText)
				]

				// 넣기 · 빼기 · 감싸기 · 위아래
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 2.f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
					[
						SNew(SComboBox<TSharedPtr<FString>>)
						.OptionsSource(&AddClassOptions)
						.OnGenerateWidget_Lambda([](TSharedPtr<FString> Name)
						{
							return SNew(STextBlock).Font(BodyFont()).Text(Name.IsValid() ? FText::FromString(*Name) : FText::GetEmpty());
						})
						.OnSelectionChanged_Lambda([this](TSharedPtr<FString> Name, ESelectInfo::Type)
						{
							if (Name.IsValid())
							{
								AddClassName = *Name;
							}
						})
						.ToolTipText(FForgeLang::Text(TEXT("넣을 위젯 종류. 엔진 · 플러그인 · 이 프로젝트의 위젯 블루프린트까지 전부 들어 있다.")))
						.Content()
						[
							SNew(STextBlock).Font(BodyFont()).Text_Lambda([this]() { return FText::FromString(AddClassName); })
						]
					]
					+ SHorizontalBox::Slot().AutoWidth().Padding(3.f, 0.f)
					[
						SNew(SBox).WidthOverride(90.f)
						[
							SNew(SEditableTextBox)
							.HintText(FForgeLang::Text(TEXT("이름")))
							.Text_Lambda([this]() { return FText::FromString(AddName); })
							.OnTextCommitted_Lambda([this](const FText& New, ETextCommit::Type) { AddName = New.ToString().TrimStartAndEnd(); })
						]
					]
					+ SHorizontalBox::Slot().AutoWidth()
					[
						SNew(SButton).OnClicked(this, &SWidgetBuilderPanel::OnAddClicked)
						.ToolTipText(FForgeLang::Text(TEXT("WB.Add — 고른 위젯 안(패널이면) 또는 그 옆에 넣는다.")))
						.Content()[ SNew(STextBlock).Font(BodyFont()).Text(LOCTEXT("Add", "+")).Margin(FMargin(6.f, 2.f)) ]
					]
				]

				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 2.f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 3.f, 0.f)
					[
						SNew(SButton).OnClicked(this, &SWidgetBuilderPanel::OnRemoveClicked)
						.ToolTipText(FForgeLang::Text(TEXT("WB.Remove — 고른 위젯과 그 아래를 지운다.")))
						.Content()[ SNew(STextBlock).Font(BodyFont()).Text(FForgeLang::Text(TEXT("지우기"))).Margin(FMargin(5.f, 2.f)) ]
					]
					+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 3.f, 0.f)
					[
						SNew(SButton).OnClicked(this, &SWidgetBuilderPanel::OnWrapClicked)
						.ToolTipText(FForgeLang::Text(TEXT("WB.Wrap — 고른 위젯을 위 칸에서 고른 종류로 감싼다(SizeBox · Border …).")))
						.Content()[ SNew(STextBlock).Font(BodyFont()).Text(FForgeLang::Text(TEXT("감싸기"))).Margin(FMargin(5.f, 2.f)) ]
					]
					+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 3.f, 0.f)
					[
						SNew(SButton).OnClicked_Lambda([this]() { return OnMoveClicked(-1); })
						.ToolTipText(FForgeLang::Text(TEXT("같은 부모 안에서 한 칸 위로.")))
						.Content()[ SNew(STextBlock).Font(BodyFont()).Text(LOCTEXT("Up", "▲")).Margin(FMargin(5.f, 2.f)) ]
					]
					+ SHorizontalBox::Slot().AutoWidth()
					[
						SNew(SButton).OnClicked_Lambda([this]() { return OnMoveClicked(1); })
						.ToolTipText(FForgeLang::Text(TEXT("같은 부모 안에서 한 칸 아래로.")))
						.Content()[ SNew(STextBlock).Font(BodyFont()).Text(LOCTEXT("Down", "▼")).Margin(FMargin(5.f, 2.f)) ]
					]
				]

				+ SVerticalBox::Slot().FillHeight(1.f)
				[
					SNew(SBorder).Padding(2.f)
					[
						SAssignNew(TreeView, STreeView<TSharedPtr<FWBTreeNode>>)
						.TreeItemsSource(&TreeRoots)
						.OnGenerateRow(this, &SWidgetBuilderPanel::MakeTreeRow)
						.OnGetChildren(this, &SWidgetBuilderPanel::GetChildNodes)
						.OnSelectionChanged(this, &SWidgetBuilderPanel::OnTreeSelectionChanged)
						.SelectionMode(ESelectionMode::Single)
					]
				]
			]

			// ---- 디테일: 위젯 + 그 위젯이 앉은 칸
			+ SSplitter::Slot().Value(0.48f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().FillHeight(0.62f)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 2.f)
					[
						SNew(STextBlock).Font(TitleFont()).Text(FForgeLang::Text(TEXT("위젯 속성")))
					]
					+ SVerticalBox::Slot().FillHeight(1.f)
					[
						WidgetDetails.ToSharedRef()
					]
				]
				+ SVerticalBox::Slot().FillHeight(0.38f).Padding(0.f, 4.f, 0.f, 0.f)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 2.f)
					[
						SNew(STextBlock).Font(TitleFont())
						.Text(FForgeLang::Text(TEXT("칸(슬롯) 속성 — 앵커 · 위치 · 크기 · 정렬 · 여백")))
					]
					+ SVerticalBox::Slot().FillHeight(1.f)
					[
						SlotDetails.ToSharedRef()
					]
				]
			]
		]

		// ================================================ 아래: 명령 · 로그
		+ SVerticalBox::Slot().AutoHeight().Padding(6.f, 4.f, 6.f, 2.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 4.f, 0.f)
			[
				SNew(STextBlock).Font(TitleFont()).Text(LOCTEXT("Raw", "WB."))
			]
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
			[
				SNew(SEditableTextBox)
				.HintText(LOCTEXT("RawHint", "Bind RetryButton OnClicked RestartLevel    ·    Style DeployButton Primary    ·    Help"))
				.Text_Lambda([this]() { return FText::FromString(RawCommand); })
				.OnTextCommitted_Lambda([this](const FText& New, ETextCommit::Type Type)
				{
					RawCommand = New.ToString();
					if (Type == ETextCommit::OnEnter)
					{
						TArray<FString> Parts;
						RawCommand.TrimStartAndEnd().ParseIntoArray(Parts, TEXT(" "), true);
						if (Parts.Num() > 0)
						{
							const FString Command = Parts[0];
							Parts.RemoveAt(0);
							RunCommand(Command, Parts);
							RawCommand.Reset();
						}
					}
				})
				.ToolTipText(FForgeLang::Text(TEXT("콘솔에 치는 것과 같다. `WB.`는 빼고 나머지만. 목록은 WB.Help.")))
			]
		]

		+ SVerticalBox::Slot().AutoHeight().Padding(6.f, 0.f, 6.f, 6.f)
		[
			SNew(SBox).HeightOverride(90.f)
			[
				SNew(SBorder).Padding(3.f)
				[
					SNew(SScrollBox)
					+ SScrollBox::Slot()
					[
						SNew(STextBlock).Font(BodyFont()).AutoWrapText(true).Text(this, &SWidgetBuilderPanel::GetLogText)
					]
				]
			]
		]
	];

	RefreshList();
	RebuildTree();
}

SWidgetBuilderPanel::~SWidgetBuilderPanel()
{
	// 창이 닫혀도 델리게이트가 남으면 사라진 위젯에 계속 말을 건다.
	if (LogHandle.IsValid())
	{
		WBApi::OnLog().Remove(LogHandle);
	}
}

// ---------------------------------------------------------------- 명령 · 목록

FReply SWidgetBuilderPanel::RunCommand(FString Command, TArray<FString> Args)
{
	WBApi::Run(Command, Args);
	RefreshList();
	RebuildTree();
	return FReply::Handled();
}

void SWidgetBuilderPanel::RefreshList()
{
	Generated.Reset();
	for (const FString& Name : WBApi::ListGenerated(Prefix))
	{
		Generated.Add(MakeShared<FString>(Name));
	}
	if (ListView.IsValid())
	{
		ListView->RequestListRefresh();
	}
}

TSharedRef<ITableRow> SWidgetBuilderPanel::MakeBlueprintRow(TSharedPtr<FString> Item, const TSharedRef<STableViewBase>& Owner)
{
	return SNew(STableRow<TSharedPtr<FString>>, Owner)
		[
			SNew(STextBlock).Font(BodyFont()).Margin(FMargin(4.f, 2.f))
			.Text(Item.IsValid() ? FText::FromString(*Item) : FText::GetEmpty())
		];
}

// ---------------------------------------------------------------- 트리

void SWidgetBuilderPanel::BuildNode(UWidget* Widget, TSharedPtr<FWBTreeNode>& OutNode)
{
	OutNode = MakeShared<FWBTreeNode>();
	OutNode->Widget = Widget;
	if (UPanelWidget* Panel = Cast<UPanelWidget>(Widget))
	{
		for (int32 Index = 0; Index < Panel->GetChildrenCount(); ++Index)
		{
			if (UWidget* Child = Panel->GetChildAt(Index))
			{
				TSharedPtr<FWBTreeNode> ChildNode;
				BuildNode(Child, ChildNode);
				OutNode->Children.Add(ChildNode);
			}
		}
	}
}

void SWidgetBuilderPanel::RebuildTree()
{
	TreeRoots.Reset();
	UWidgetBlueprint* Blueprint = WBApi::CurrentTarget();
	ShownBlueprint = Blueprint;
	if (Blueprint && Blueprint->WidgetTree && Blueprint->WidgetTree->RootWidget)
	{
		TSharedPtr<FWBTreeNode> Root;
		BuildNode(Blueprint->WidgetTree->RootWidget, Root);
		TreeRoots.Add(Root);
	}
	if (TreeView.IsValid())
	{
		TreeView->RequestTreeRefresh();
		for (const TSharedPtr<FWBTreeNode>& Node : TreeRoots)
		{
			ExpandAll(Node);
		}
	}
	// 다시 만들어도 보고 있던 위젯을 놓치지 않는다.
	SelectWidgetByName(SelectedName);
}

void SWidgetBuilderPanel::ExpandAll(const TSharedPtr<FWBTreeNode>& Node)
{
	if (!Node.IsValid() || !TreeView.IsValid())
	{
		return;
	}
	TreeView->SetItemExpansion(Node, true);
	for (const TSharedPtr<FWBTreeNode>& Child : Node->Children)
	{
		ExpandAll(Child);
	}
}

void SWidgetBuilderPanel::GetChildNodes(TSharedPtr<FWBTreeNode> Node, TArray<TSharedPtr<FWBTreeNode>>& OutChildren)
{
	if (Node.IsValid())
	{
		OutChildren = Node->Children;
	}
}

TSharedRef<ITableRow> SWidgetBuilderPanel::MakeTreeRow(TSharedPtr<FWBTreeNode> Node, const TSharedRef<STableViewBase>& Owner)
{
	const UWidget* Widget = Node.IsValid() ? Node->Widget.Get() : nullptr;
	const FText Name = Widget ? FText::FromString(Widget->GetName()) : FForgeLang::Text(TEXT("(없어짐)"));
	const FText Kind = Widget ? FText::FromString(Widget->GetClass()->GetName()) : FText::GetEmpty();
	// C++ 부모가 받는 이름(`Is Variable`)은 눈에 띄어야 한다. 그 이름이 틀리면 기능이 안 이어진다.
	const bool bBound = Widget && Widget->bIsVariable;

	return SNew(STableRow<TSharedPtr<FWBTreeNode>>, Owner)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(STextBlock)
				.Font(bBound ? TitleFont() : BodyFont())
				.Text(Name)
				.Margin(FMargin(2.f, 2.f, 6.f, 2.f))
			]
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
			[
				SNew(STextBlock).Font(BodyFont()).Text(Kind).ColorAndOpacity(FSlateColor::UseSubduedForeground())
			]
		];
}

void SWidgetBuilderPanel::OnTreeSelectionChanged(TSharedPtr<FWBTreeNode> Node, ESelectInfo::Type Info)
{
	UWidget* Widget = Node.IsValid() ? Node->Widget.Get() : nullptr;
	SelectedName = Widget ? Widget->GetFName() : NAME_None;
	ShowDetailsFor(Widget);
}

void SWidgetBuilderPanel::SelectWidgetByName(FName Name)
{
	if (Name.IsNone() || !TreeView.IsValid())
	{
		return;
	}
	TFunction<TSharedPtr<FWBTreeNode>(const TSharedPtr<FWBTreeNode>&)> Find =
		[&Find, Name](const TSharedPtr<FWBTreeNode>& Node) -> TSharedPtr<FWBTreeNode>
	{
		if (Node.IsValid() && Node->Widget.IsValid() && Node->Widget->GetFName() == Name)
		{
			return Node;
		}
		for (const TSharedPtr<FWBTreeNode>& Child : Node->Children)
		{
			if (TSharedPtr<FWBTreeNode> Found = Find(Child))
			{
				return Found;
			}
		}
		return nullptr;
	};

	for (const TSharedPtr<FWBTreeNode>& Root : TreeRoots)
	{
		if (TSharedPtr<FWBTreeNode> Found = Find(Root))
		{
			TreeView->SetSelection(Found, ESelectInfo::Direct);
			ShowDetailsFor(Found->Widget.Get());
			return;
		}
	}
	// 없어졌다(지웠거나 이름이 바뀌었다).
	SelectedName = NAME_None;
	ShowDetailsFor(nullptr);
}

UWidget* SWidgetBuilderPanel::GetSelectedWidget() const
{
	if (!TreeView.IsValid())
	{
		return nullptr;
	}
	const TArray<TSharedPtr<FWBTreeNode>> Selected = TreeView->GetSelectedItems();
	return Selected.Num() > 0 && Selected[0].IsValid() ? Selected[0]->Widget.Get() : nullptr;
}

// ---------------------------------------------------------------- 디테일

void SWidgetBuilderPanel::ShowDetailsFor(UWidget* Widget)
{
	if (WidgetDetails.IsValid())
	{
		WidgetDetails->SetObject(Widget, true);
	}
	if (SlotDetails.IsValid())
	{
		// 칸은 부모가 정한다 — 캔버스면 앵커 · 위치 · 크기, 세로 상자면 여백 · 정렬 · 채움.
		SlotDetails->SetObject(WBApi::GetSlotObject(Widget), true);
	}
}

void SWidgetBuilderPanel::OnDetailsChanged(const FPropertyChangedEvent& Event)
{
	// 디테일 패널이 값을 바꿨다. 블루프린트를 더럽혀야 저장 · 컴파일에 실린다.
	WBApi::NotifyChanged(false);
}

// ---------------------------------------------------------------- 구조 바꾸기

FReply SWidgetBuilderPanel::OnAddClicked()
{
	const UWidget* Selected = GetSelectedWidget();
	const FString Kind = AddClassName.IsEmpty() ? TEXT("TextBlock") : AddClassName;
	const FString Name = AddName.IsEmpty() ? Kind : AddName;
	// 고른 것이 패널이면 그 안에, 아니면 그 위젯의 부모 안에 넣는다.
	FString Parent;
	if (Selected)
	{
		Parent = Selected->IsA<UPanelWidget>() ? Selected->GetName() : GetNameSafe(Selected->GetParent());
	}

	TArray<FString> Args = { Kind, Name };
	if (!Parent.IsEmpty() && Parent != TEXT("None"))
	{
		Args.Add(Parent);
	}
	AddName.Reset();
	return RunCommand(TEXT("Add"), Args);
}

FReply SWidgetBuilderPanel::OnRemoveClicked()
{
	const UWidget* Selected = GetSelectedWidget();
	if (!Selected)
	{
		return FReply::Handled();
	}
	const FString Name = Selected->GetName();
	SelectedName = NAME_None;
	return RunCommand(TEXT("Remove"), { Name });
}

FReply SWidgetBuilderPanel::OnWrapClicked()
{
	const UWidget* Selected = GetSelectedWidget();
	if (!Selected)
	{
		return FReply::Handled();
	}
	const FString Kind = AddClassName.IsEmpty() ? TEXT("SizeBox") : AddClassName;
	const FString Name = AddName.IsEmpty() ? Selected->GetName() + TEXT("Box") : AddName;
	AddName.Reset();
	return RunCommand(TEXT("Wrap"), { Selected->GetName(), Kind, Name });
}

FReply SWidgetBuilderPanel::OnMoveClicked(int32 Delta)
{
	const UWidget* Selected = GetSelectedWidget();
	UPanelWidget* Parent = Selected ? Selected->GetParent() : nullptr;
	if (!Selected || !Parent)
	{
		return FReply::Handled();
	}
	const int32 Index = Parent->GetChildIndex(const_cast<UWidget*>(Selected));
	const int32 Wanted = FMath::Clamp(Index + Delta, 0, Parent->GetChildrenCount() - 1);
	if (Index == Wanted)
	{
		return FReply::Handled();
	}
	return RunCommand(TEXT("Move"), { Selected->GetName(), Parent->GetName(), FString::FromInt(Wanted) });
}

// ---------------------------------------------------------------- 표시

FText SWidgetBuilderPanel::GetTargetText() const
{
	const FString Target = WBApi::CurrentTargetName();
	return Target.IsEmpty()
		? FForgeLang::Text(TEXT("대상: 없음 — 왼쪽에서 고르세요"))
		: FText::Format(FForgeLang::Text(TEXT("{0} 트리")), FText::FromString(Target));
}

FText SWidgetBuilderPanel::GetLogText() const
{
	return Log.Num() > 0 ? FText::FromString(FString::Join(Log, TEXT("\n"))) : FForgeLang::Text(TEXT("여기에 빌더가 하는 말이 적힌다."));
}

#undef LOCTEXT_NAMESPACE

TSharedRef<SWidget> MakeWidgetBuilderPanel()
{
	return SNew(SWidgetBuilderPanel);
}
