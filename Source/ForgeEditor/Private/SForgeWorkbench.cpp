#include "SForgeWorkbench.h"
#include "ForgeLang.h"
#include "ForgeSettings.h"

#include "ForgeBalance.h"
#include "ForgeOps.h"
#include "ForgeOverrideTable.h"
#include "LevelBuilderSettings.h"
#include "WidgetBuilderPanel.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "Editor.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "Brushes/SlateDynamicImageBrush.h"
#include "EdGraph/EdGraph.h"
#include "EdGraph/EdGraphNode.h"
#include "EdGraph/EdGraphPin.h"
#include "EdGraphSchema_K2.h"
#include "Engine/Blueprint.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformApplicationMisc.h"
#include "HAL/PlatformProcess.h"
#include "IDetailsView.h"
#include "IImageWrapper.h"
#include "IImageWrapperModule.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/FileHelper.h"
#include "Misc/MessageDialog.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "PropertyEditorModule.h"
#include "Interfaces/IPluginManager.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Styling/AppStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Input/SSearchBox.h"
#include "Widgets/Input/SSegmentedControl.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SSplitter.h"
#include "Widgets/Layout/SWidgetSwitcher.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Views/SHeaderRow.h"

#define LOCTEXT_NAMESPACE "ForgeWorkbench"

namespace
{
	// 창 글자는 모두 여기를 지난다 — 영어 모드면 표(`Resources/Lang/en.tsv`)로 옮긴다
	FText T(const FString& S) { return FForgeLang::Text(S); }

	/** 버튼 한 줄에 여럿 — 창마다 같은 모양으로. */
	TSharedRef<SWidget> Button(const FString& Label, const FString& Tip, TFunction<void()> OnClick)
	{
		return SNew(SBox).Padding(FMargin(0.f, 0.f, 4.f, 4.f))
		[
			SNew(SButton)
			.Text(T(Label))
			.ToolTipText(T(Tip))
			.OnClicked_Lambda([OnClick]() { OnClick(); return FReply::Handled(); })
		];
	}

	/** 그 탭에서 가장 자주 누르는 단추 — 줄마다 하나만. 모든 단추가 같은 회색이라 어디부터 누를지 안 보였다. */
	TSharedRef<SWidget> PrimaryButton(const FString& Label, const FString& Tip, TFunction<void()> OnClick)
	{
		return SNew(SBox).Padding(FMargin(0.f, 0.f, 4.f, 4.f))
		[
			SNew(SButton)
			.ButtonStyle(&FAppStyle::Get().GetWidgetStyle<FButtonStyle>("PrimaryButton"))
			.Text(T(Label))
			.ToolTipText(T(Tip))
			.OnClicked_Lambda([OnClick]() { OnClick(); return FReply::Handled(); })
		];
	}

	/** 되돌리기 어려운 일(지우기) — 옆 단추와 같은 모양이면 잘못 누른다 */
	TSharedRef<SWidget> DangerButton(const FString& Label, const FString& Tip, TFunction<void()> OnClick)
	{
		return SNew(SBox).Padding(FMargin(12.f, 0.f, 4.f, 4.f))
		[
			SNew(SButton)
			.ButtonColorAndOpacity(FLinearColor(0.55f, 0.12f, 0.1f))
			.Text(T(Label))
			.ToolTipText(T(Tip))
			.OnClicked_Lambda([OnClick]() { OnClick(); return FReply::Handled(); })
		];
	}

	TSharedRef<SWidget> Search(const FString& Hint, TFunction<void(const FString&)> OnChange, float Width = 220.f)
	{
		return SNew(SBox).WidthOverride(Width).Padding(FMargin(0.f, 0.f, 8.f, 4.f))
		[
			SNew(SSearchBox)
			.HintText(T(Hint))
			.OnTextChanged_Lambda([OnChange](const FText& Text) { OnChange(Text.ToString()); })
		];
	}

	TSharedRef<SWidget> Field(const FString& Label, TAttribute<FText> Value, TFunction<void(const FString&)> OnChange, float Width = 160.f)
	{
		return SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 4.f, 0.f)
			[
				SNew(STextBlock).Text(T(Label))
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 8.f, 0.f)
			[
				SNew(SBox).WidthOverride(Width)
				[
					SNew(SEditableTextBox)
					.Text(Value)
					.OnTextCommitted_Lambda([OnChange](const FText& Text, ETextCommit::Type) { OnChange(Text.ToString()); })
				]
			];
	}

	TSharedRef<IDetailsView> MakeDetails()
	{
		FPropertyEditorModule& Editor = FModuleManager::LoadModuleChecked<FPropertyEditorModule>(TEXT("PropertyEditor"));
		FDetailsViewArgs Args;
		Args.bHideSelectionTip = true;
		Args.bAllowSearch = true;
		Args.NameAreaSettings = FDetailsViewArgs::ObjectsUseNameArea;
		return Editor.CreateDetailView(Args);
	}

	const FSlateColor WarnColor(FLinearColor(1.f, 0.62f, 0.25f));
	const FSlateColor OverrideColor(FLinearColor(0.45f, 0.85f, 1.f));
}

// ============================================================================ 작업대

TWeakPtr<SForgeWorkbench> SForgeWorkbench::Last;

void SForgeWorkbench::Construct(const FArguments& InArgs)
{
	Last = SharedThis(this);
	LogHandle = ForgeOps::OnLog().AddLambda([this](const FString& Message, bool bWarning)
	{
		LastMessage = Message;
		bLastWarning = bWarning;
	});

	static const TCHAR* Names[] = { TEXT("위젯"), TEXT("레벨"), TEXT("수치표"), TEXT("블루프린트"), TEXT("에셋"), TEXT("콘솔") };
	// 창을 다시 열면 마지막 탭으로 — 늘 위젯 탭부터 열려 콘솔 · 수치 탭을 쓰는 사람은 매번 한 번 더 눌렀다.
	GConfig->GetInt(TEXT("Anvil"), TEXT("Tab"), Tab, GEditorPerProjectIni);
	Tab = FMath::Clamp(Tab, 0, (int32)UE_ARRAY_COUNT(Names) - 1);
	TSharedRef<SSegmentedControl<int32>> Tabs = SNew(SSegmentedControl<int32>)
		.Value_Lambda([this]() { return Tab; })
		.OnValueChanged_Lambda([this](int32 Value)
		{
			Tab = Value;
			GConfig->SetInt(TEXT("Anvil"), TEXT("Tab"), Tab, GEditorPerProjectIni);
		});
	for (int32 i = 0; i < UE_ARRAY_COUNT(Names); ++i)
	{
		Tabs->AddSlot(i).Text(T(Names[i]));
	}

	ChildSlot
	[
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(8.f, 6.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 12.f, 0.f)
			[
				SNew(STextBlock).Text(LOCTEXT("Title", "ANVIL")).Font(FAppStyle::GetFontStyle("HeadingExtraSmall"))
			]
			+ SHorizontalBox::Slot().AutoWidth()
			[
				Tabs
			]
			+ SHorizontalBox::Slot().FillWidth(1.f) [ SNullWidget::NullWidget ]
			// 판 번호 · 도움말 — 어느 판을 쓰는지, 명령 · 스펙 문법을 어디서 보는지 창 안에 없었다
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
			[
				SNew(STextBlock)
				.ColorAndOpacity(FSlateColor::UseSubduedForeground())
				.Text_Lambda([]()
				{
					const TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(TEXT("Forge"));
					return FText::FromString(Plugin.IsValid() ? TEXT("v") + Plugin->GetDescriptor().VersionName : FString());
				})
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				Button(TEXT("도움말"), TEXT("README — 명령 · 스펙 문법 · 설정"), []()
				{
					const TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(TEXT("Forge"));
					const FString Url = Plugin.IsValid() && !Plugin->GetDescriptor().DocsURL.IsEmpty() ? Plugin->GetDescriptor().DocsURL : FString(TEXT("https://github.com/O3O-2022/Anvil#readme"));
					FPlatformProcess::LaunchURL(*Url, nullptr, nullptr);
				})
			]
		]
		+ SVerticalBox::Slot().FillHeight(1.f)
		[
			SNew(SWidgetSwitcher)
			.WidgetIndex_Lambda([this]() { return Tab; })
			+ SWidgetSwitcher::Slot() [ MakeWidgetBuilderPanel() ]
			+ SWidgetSwitcher::Slot() [ SNew(SForgeLevelTab) ]
			+ SWidgetSwitcher::Slot() [ SNew(SForgeBalanceTab) ]
			+ SWidgetSwitcher::Slot() [ SNew(SForgeBlueprintTab) ]
			+ SWidgetSwitcher::Slot() [ SNew(SForgeAssetTab) ]
			+ SWidgetSwitcher::Slot() [ SNew(SForgeConsoleTab) ]
		]
		// 맨 아래 한 줄 — 어느 탭에 있든 마지막으로 한 말(특히 경고)이 보이게. 탭을 옮겨야 결과를 알 수 있으면 놓친다.
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SBorder).BorderImage(FAppStyle::GetBrush("ToolPanel.GroupBorder")).Padding(FMargin(8.f, 3.f))
			[
				SNew(STextBlock)
				.Text_Lambda([this]() { return T(LastMessage); })
				.ColorAndOpacity_Lambda([this]() { return bLastWarning ? WarnColor : FSlateColor::UseSubduedForeground(); })
			]
		]
	];
}

bool SForgeWorkbench::Show(const FString& Where, const FString& What)
{
	TSharedPtr<SForgeWorkbench> Bench = Last.Pin();
	if (!Bench.IsValid())
	{
		return false;
	}
	if (Where.Equals(TEXT("level"), ESearchCase::IgnoreCase))
	{
		Bench->SetTab(1);
		TSharedPtr<SForgeLevelTab> Level = SForgeLevelTab::Last.Pin();
		return Level.IsValid() && Level->Pick(What);
	}
	if (Where.Equals(TEXT("bp"), ESearchCase::IgnoreCase))
	{
		Bench->SetTab(3);
		if (TSharedPtr<SForgeBlueprintTab> Bp = SForgeBlueprintTab::Last.Pin())
		{
			Bp->Open(What);
			return true;
		}
		return false;
	}
	if (Where.Equals(TEXT("assets"), ESearchCase::IgnoreCase))
	{
		Bench->SetTab(4);
		if (TSharedPtr<SForgeAssetTab> Assets = SForgeAssetTab::Last.Pin())
		{
			Assets->ShowFolder(What);
			return true;
		}
	}
	return false;
}

SForgeWorkbench::~SForgeWorkbench()
{
	ForgeOps::OnLog().Remove(LogHandle);
}

// ============================================================================ 레벨

TWeakPtr<SForgeLevelTab> SForgeLevelTab::Last;
TWeakPtr<SForgeBlueprintTab> SForgeBlueprintTab::Last;
TWeakPtr<SForgeAssetTab> SForgeAssetTab::Last;

bool SForgeLevelTab::Pick(const FString& Name)
{
	if (!SpecFilter.IsEmpty())
	{
		SpecFilter.Reset();
		ApplySpecFilter();
	}
	for (const TSharedPtr<FString>& Spec : Specs)
	{
		if (Spec.IsValid() && Spec->Equals(Name, ESearchCase::IgnoreCase))
		{
			SpecList->SetSelection(Spec);
			SpecList->RequestScrollIntoView(Spec);
			ShowSpec(*Spec);
			return true;
		}
	}
	return false;
}

void SForgeLevelTab::Construct(const FArguments& InArgs)
{
	Last = SharedThis(this);
	ChildSlot
	[
		SNew(SSplitter)
		+ SSplitter::Slot().Value(0.25f)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(6.f)
			[
				SNew(SWrapBox).UseAllottedSize(true)
				+ SWrapBox::Slot() [ Button(TEXT("새로고침"), TEXT("스펙 폴더를 다시 읽는다"), [this]() { RefreshSpecs(); }) ]
				+ SWrapBox::Slot() [ PrimaryButton(TEXT("검사"), TEXT("LB.Check — 시야선 · 걸어서 거리 · 엄폐 · 공정성"), [this]()
				{
					if (!Selected().IsEmpty())
					{
						ForgeOps::RunLine(TEXT("LB.Check ") + Selected());
						ShowSpec(Selected());
					}
				}) ]
				+ SWrapBox::Slot() [ Button(TEXT("레벨에 짓기"), TEXT("LB.Build — 지금 연 레벨에 스펙을 세운다(저장하면 레벨에 남는다)"), [this]()
				{
					if (!Selected().IsEmpty())
					{
						ForgeOps::RunLine(TEXT("LB.Build ") + Selected());
					}
				}) ]
				+ SWrapBox::Slot() [ Button(TEXT("다시 세우기"), TEXT("LB.Reload — 레벨에 놓인 스펙을 파일에서 다시"), []() { ForgeOps::RunLine(TEXT("LB.Reload")); }) ]
				+ SWrapBox::Slot() [ Button(TEXT("스펙 열기"), TEXT("텍스트 편집기로 연다"), [this]()
				{
					if (!Selected().IsEmpty())
					{
						const FString Path = FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectDir(), GetDefault<ULevelBuilderSettings>()->SpecDirectory, Selected() + TEXT(".lvl")));
						FPlatformProcess::LaunchFileInDefaultExternalApplication(*Path);
					}
				}) ]
			]
			// 게임이 설정에 적은 단추(`LevelActions` — 새 맵 올리기 같은 그 게임만의 일)
			+ SVerticalBox::Slot().AutoHeight().Padding(6.f, 0.f, 6.f, 6.f)
			[
				MakeLevelActions()
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(6.f, 0.f, 0.f, 2.f)
			[
				Search(TEXT("스펙 찾기"), [this](const FString& Text) { SpecFilter = Text; ApplySpecFilter(); }, 400.f)
			]
			+ SVerticalBox::Slot().FillHeight(1.f)
			[
				SAssignNew(SpecList, SListView<TSharedPtr<FString>>)
				.ListItemsSource(&Specs)
				.OnGenerateRow_Lambda([](TSharedPtr<FString> Item, const TSharedRef<STableViewBase>& Owner)
				{
					return SNew(STableRow<TSharedPtr<FString>>, Owner).Padding(FMargin(6.f, 3.f)) [ SNew(STextBlock).Text(T(*Item)) ];
				})
				.OnSelectionChanged_Lambda([this](TSharedPtr<FString> Item, ESelectInfo::Type)
				{
					if (Item.IsValid())
					{
						ShowSpec(*Item);
					}
				})
			]
		]
		+ SSplitter::Slot().Value(0.75f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(0.42f).Padding(6.f)
			[
				SNew(SBorder).BorderImage(FAppStyle::GetBrush("ToolPanel.DarkGroupBorder")).Padding(8.f)
				[
					SNew(SScrollBox)
					+ SScrollBox::Slot()
					[
						SAssignNew(ReportBox, SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight()
						[
							SNew(STextBlock).AutoWrapText(true).ColorAndOpacity(FSlateColor::UseSubduedForeground())
							.Text(FForgeLang::Text(TEXT("왼쪽에서 스펙을 고르면 검사 보고서가 여기 뜬다.")))
						]
					]
				]
			]
			+ SHorizontalBox::Slot().FillWidth(0.58f).Padding(6.f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SSegmentedControl<int32>)
					.Value_Lambda([this]() { return ImageKind; })
					.OnValueChanged_Lambda([this](int32 Value) { ImageKind = Value; ShowSpec(Selected()); })
					+ SSegmentedControl<int32>::Slot(0).Text(FForgeLang::Text(TEXT("검사 그림")))
					+ SSegmentedControl<int32>::Slot(1).Text(FForgeLang::Text(TEXT("봇 시험 판")))
				]
				+ SVerticalBox::Slot().FillHeight(1.f).Padding(0.f, 6.f, 0.f, 0.f)
				[
					SNew(SScaleBox).Stretch(EStretch::ScaleToFit)
					[
						SAssignNew(MapImage, SImage)
					]
				]
			]
		]
	];
	RefreshSpecs();
}

TSharedRef<SWidget> SForgeLevelTab::MakeLevelActions()
{
	const TArray<FForgeLevelAction>& Actions = GetDefault<UForgeSettings>()->LevelActions;
	if (Actions.Num() == 0)
	{
		return SNullWidget::NullWidget;
	}
	TSharedRef<SWrapBox> Box = SNew(SWrapBox).UseAllottedSize(true);
	Box->AddSlot()
	[
		SNew(STextBlock).Text_Lambda([]()
		{
			const UWorld* World = GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
			return T(FString::Printf(TEXT("지금 연 맵: %s  "), World ? *World->GetMapName() : TEXT("-")));
		})
	];
	for (const FForgeLevelAction& Action : Actions)
	{
		const FString Command = Action.Command;
		Box->AddSlot()
		[
			Button(Action.Label, Action.Tooltip.IsEmpty() ? Command : Action.Tooltip, [this, Command]()
			{
				const UWorld* World = GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
				FString Line = Command.Replace(TEXT("{Level}"), World ? *World->GetMapName() : TEXT(""));
				Line = Line.Replace(TEXT("{Spec}"), *Selected());
				ForgeOps::RunLine(Line);
			})
		];
	}
	return Box;
}

void SForgeLevelTab::RefreshSpecs()
{
	AllSpecs.Reset();
	TArray<FString> Files;
	const FString Dir = FPaths::Combine(FPaths::ProjectDir(), GetDefault<ULevelBuilderSettings>()->SpecDirectory);
	IFileManager::Get().FindFiles(Files, *FPaths::Combine(Dir, TEXT("*.lvl")), true, false);
	Files.Sort();
	for (const FString& File : Files)
	{
		AllSpecs.Add(MakeShared<FString>(FPaths::GetBaseFilename(File)));
	}
	ApplySpecFilter();
}

void SForgeLevelTab::ApplySpecFilter()
{
	Specs.Reset();
	for (const TSharedPtr<FString>& Spec : AllSpecs)
	{
		if (SpecFilter.IsEmpty() || Spec->Contains(SpecFilter))
		{
			Specs.Add(Spec);
		}
	}
	if (SpecList.IsValid())
	{
		SpecList->RequestListRefresh();
	}
}

FString SForgeLevelTab::Selected() const
{
	const TArray<TSharedPtr<FString>> Items = SpecList.IsValid() ? SpecList->GetSelectedItems() : TArray<TSharedPtr<FString>>();
	return Items.Num() > 0 && Items[0].IsValid() ? *Items[0] : FString();
}

void SForgeLevelTab::ShowSpec(const FString& Name)
{
	if (Name.IsEmpty())
	{
		return;
	}
	const FString Dir = FPaths::Combine(FPaths::ProjectDir(), GetDefault<ULevelBuilderSettings>()->ReportDirectory);
	FString Report, Bots;
	FFileHelper::LoadFileToString(Report, *FPaths::Combine(Dir, Name + TEXT("_check.txt")));
	FFileHelper::LoadFileToString(Bots, *FPaths::Combine(Dir, Name + TEXT("_bots.txt")));
	FString Text = Report.IsEmpty() ? FString(TEXT("검사 보고서가 없다 — [검사]를 누를 것.")) : Report;
	if (!Bots.IsEmpty())
	{
		Text += TEXT("\n\n") + Bots;
	}
	// 보고서는 줄마다 옮긴다 — 표의 틀이 한 줄씩이다(레벨 빌더는 한국어로 적는다)
	TArray<FString> ReportLines;
	Text.ParseIntoArrayLines(ReportLines, false);
	ReportBox->ClearChildren();
	static const FSlateColor ErrorColor(FLinearColor(1.f, 0.35f, 0.3f));
	for (int32 i = 0; i < ReportLines.Num(); ++i)
	{
		const FString Line = FForgeLang::Tr(ReportLines[i]);
		// 머리줄은 "경고 1"처럼 개수만 말한다 — 색은 본문 줄에만
		const bool bError = i > 0 && (Line.Contains(TEXT("Error")) || Line.Contains(TEXT("오류")));
		const bool bWarning = i > 0 && !bError && (Line.Contains(TEXT("Warning")) || Line.Contains(TEXT("경고")));
		// 머리줄(맵 이름 · 경고 수)은 굵게, 오류는 빨강 · 경고는 주황 — 나머지 숫자 줄은 그대로
		ReportBox->AddSlot().AutoHeight().Padding(0.f, i == 0 ? 0.f : 1.f)
		[
			SNew(STextBlock)
			.AutoWrapText(true)
			.Text(FText::FromString(Line))
			.Font(i == 0 ? FAppStyle::GetFontStyle("NormalFontBold") : FAppStyle::GetFontStyle("NormalFont"))
			.ColorAndOpacity(bError ? ErrorColor : bWarning ? WarnColor : FSlateColor::UseForeground())
		];
	}
	LoadImage(FPaths::Combine(Dir, Name + (ImageKind == 0 ? TEXT("_map.png") : TEXT("_bots.png"))));
}

void SForgeLevelTab::LoadImage(const FString& Path)
{
	// **파일에서 매번 새로 읽는다.** 이름으로 브러시를 만들면 Slate가 처음 읽은 그림을 붙들고 있어서, 다시 검사해도 옛 그림이 보인다.
	TArray<uint8> Compressed;
	MapBrush.Reset();
	if (FFileHelper::LoadFileToArray(Compressed, *Path))
	{
		IImageWrapperModule& Wrappers = FModuleManager::LoadModuleChecked<IImageWrapperModule>(TEXT("ImageWrapper"));
		TSharedPtr<IImageWrapper> Png = Wrappers.CreateImageWrapper(EImageFormat::PNG);
		TArray<uint8> Raw;
		if (Png.IsValid() && Png->SetCompressed(Compressed.GetData(), Compressed.Num()) && Png->GetRaw(ERGBFormat::BGRA, 8, Raw))
		{
			static int32 Serial = 0;
			MapBrush = FSlateDynamicImageBrush::CreateWithImageData(FName(*FString::Printf(TEXT("ForgeMap_%d"), ++Serial)),
				FVector2D(Png->GetWidth(), Png->GetHeight()), Raw);
		}
	}
	MapImage->SetImage(MapBrush.IsValid() ? MapBrush.Get() : FAppStyle::GetNoBrush());
}

// ============================================================================ 무기 수치

class SForgeBalanceRowWidget : public SMultiColumnTableRow<TSharedPtr<FForgeBalanceRow>>
{
public:
	SLATE_BEGIN_ARGS(SForgeBalanceRowWidget) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs, const TSharedRef<STableViewBase>& Owner, TSharedPtr<FForgeBalanceRow> InRow)
	{
		Row = InRow;
		SMultiColumnTableRow::Construct(FSuperRowType::FArguments().Padding(FMargin(0.f, 1.f)), Owner);
	}

	virtual TSharedRef<SWidget> GenerateWidgetForColumn(const FName& ColumnName) override
	{
		if (ColumnName == TEXT("__Name"))
		{
			const TArray<FString> Shared = ForgeBalance::Table().GetSharedWith(Row->Section);
			return SNew(SBox).Padding(FMargin(6.f, 2.f)).VAlign(VAlign_Center)
			[
				SNew(STextBlock)
				.Text(T(Row->Section))
				.OverflowPolicy(ETextOverflowPolicy::Ellipsis)
				.ToolTipText(T(Shared.Num() > 0 ? FString::Printf(TEXT("표에서 %s 와(과) 한 절을 쓴다 — 고치면 같이 바뀐다"), *FString::Join(Shared, TEXT(", "))) : Row->Section))
			];
		}
		const FString Column = ColumnName.ToString();
		TSharedPtr<FForgeBalanceRow> Captured = Row;
		return SNew(SBox).Padding(FMargin(2.f, 1.f))
		[
			SNew(SEditableTextBox)
			.Justification(ETextJustify::Right)
			.Text_Lambda([Captured, Column]() { return T(ForgeBalance::EffectiveValue(*Captured, Column)); })
			.ForegroundColor_Lambda([Captured, Column]()
			{
				return ForgeBalance::IsOverridden(*Captured, Column) ? OverrideColor : FSlateColor::UseForeground();
			})
			.ToolTipText_Lambda([Captured, Column]()
			{
				FString Table;
				const bool bOverride = ForgeBalance::Table().FindValue(Captured->Section, Column, Table);
				return T(FString::Printf(TEXT("%s\n블루프린트 값: %s\n표: %s"), *Column, *ForgeBalance::BlueprintValue(*Captured, Column),
					bOverride ? *Table : TEXT("(안 적음 — 블루프린트 · 부모 절 값)")));
			})
			.OnTextCommitted_Lambda([Captured, Column](const FText& Text, ETextCommit::Type Commit)
			{
				if (Commit != ETextCommit::OnCleared)
				{
					ForgeBalance::SetValue(*Captured, Column, Text.ToString().TrimStartAndEnd());
				}
			})
		];
	}

private:
	TSharedPtr<FForgeBalanceRow> Row;
};

void SForgeBalanceTab::Construct(const FArguments& InArgs)
{
	ChildSlot
	[
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(6.f)
		[
			SNew(SWrapBox).UseAllottedSize(true)
			+ SWrapBox::Slot() [ Search(TEXT("블루프린트 찾기"), [this](const FString& Text) { RowFilter = Text; ApplyRowFilter(); }) ]
			+ SWrapBox::Slot() [ Button(TEXT("새로고침"), TEXT("표 파일과 블루프린트를 다시 읽는다"), [this]() { ForgeBalance::Table().Reload(); Refresh(); }) ]
			+ SWrapBox::Slot() [ Button(TEXT("표 파일 열기"), TEXT("텍스트 편집기로 — 주석(왜 이 숫자인지)은 거기서"), []()
			{
				FPlatformProcess::LaunchFileInDefaultExternalApplication(*ForgeBalance::Table().GetAbsolutePath());
			}) ]
			+ SWrapBox::Slot() [ Button(TEXT("플레이 중 게임에 적용"), TEXT("설정의 다시 읽기 명령(예: MyGame.ReloadBalance)을 PIE에 친다"), []() { ForgeBalance::PushToPlaySession(); }) ]
			+ SWrapBox::Slot() [ Button(TEXT("블루프린트에 굽기"), TEXT("표의 값을 블루프린트 기본값에 써 넣고 저장한다. 표는 그대로 정본"), [this]()
			{
				if (FMessageDialog::Open(EAppMsgType::YesNo, FForgeLang::Text(TEXT("표에 적힌 값을 블루프린트 기본값에 써 넣고 저장합니다. 계속할까요?"))) == EAppReturnType::Yes)
				{
					ForgeBalance::BakeIntoBlueprints();
					Refresh();
				}
			}) ]
			+ SWrapBox::Slot().VAlign(VAlign_Center)
			[
				SNew(STextBlock)
				.ColorAndOpacity(FSlateColor::UseSubduedForeground())
				.Text_Lambda([this]() { return T(FString::Printf(TEXT("블루프린트 %d / %d · 칸 %d  ·  파란 값 = 표, 흰 값 = 블루프린트"), Rows.Num(), AllRows.Num(), Columns.Num())); })
				.ToolTipText_Lambda([]() { return FText::FromString(ForgeBalance::Table().GetAbsolutePath()); })
			]
		]
		+ SVerticalBox::Slot().FillHeight(1.f)
		[
			SAssignNew(ListHolder, SBox)
		]
	];
	Refresh();
}

void SForgeBalanceTab::Refresh()
{
	Columns = ForgeBalance::Columns();
	AllRows.Reset();
	for (const FForgeBalanceRow& Row : ForgeBalance::CollectRows())
	{
		AllRows.Add(MakeShared<FForgeBalanceRow>(Row));
	}
	// 칸이 바뀔 수 있으므로 머리줄째 새로 만든다.
	// 칸 너비는 고정 + 가로 스크롤 — 창 너비에 나눠 담으면 칸이 열다섯을 넘을 때 이름(`FireRateRPM` → `FireRateF`)과 값이 잘렸다.
	// 칸 너비는 이름 길이에 맞추고(글자당 약 7.5px) 사람이 끌어 바꿀 수 있다.
	Header = SNew(SHeaderRow) + SHeaderRow::Column(TEXT("__Name")).DefaultLabel(FForgeLang::Text(TEXT("블루프린트"))).ManualWidth(230.f);
	for (const FString& Column : Columns)
	{
		FString Short = Column;
		Column.Split(TEXT("."), nullptr, &Short, ESearchCase::CaseSensitive, ESearchDir::FromEnd);
		Header->AddColumn(SHeaderRow::Column(FName(*Column)).DefaultLabel(T(Short)).DefaultTooltip(T(Column))
			.ManualWidth(FMath::Clamp(Short.Len() * 7.5f + 24.f, 72.f, 170.f)));
	}
	ListHolder->SetContent(
		SNew(SScrollBox).Orientation(Orient_Horizontal)
		+ SScrollBox::Slot()
		[
			SAssignNew(List, SListView<TSharedPtr<FForgeBalanceRow>>)
			.ListItemsSource(&Rows)
			.HeaderRow(Header)
			.OnGenerateRow(this, &SForgeBalanceTab::MakeRow)
		]);
	ApplyRowFilter();
}

void SForgeBalanceTab::ApplyRowFilter()
{
	Rows.Reset();
	for (const TSharedPtr<FForgeBalanceRow>& Row : AllRows)
	{
		if (RowFilter.IsEmpty() || Row->Section.Contains(RowFilter))
		{
			Rows.Add(Row);
		}
	}
	if (List.IsValid())
	{
		List->RequestListRefresh();
	}
}

TSharedRef<ITableRow> SForgeBalanceTab::MakeRow(TSharedPtr<FForgeBalanceRow> Row, const TSharedRef<STableViewBase>& Owner)
{
	return SNew(SForgeBalanceRowWidget, Owner, Row);
}

// ============================================================================ 블루프린트

void SForgeBlueprintTab::Construct(const FArguments& InArgs)
{
	Last = SharedThis(this);
	Details = MakeDetails();
	Details->OnFinishedChangingProperties().AddLambda([this](const FPropertyChangedEvent&)
	{
		// 클래스 기본값만 바뀌었다 — 컴파일은 필요 없고 더럽히기만.
		if (UBlueprint* BP = Blueprint.Get())
		{
			FBlueprintEditorUtils::MarkBlueprintAsModified(BP);
		}
	});

	ChildSlot
	[
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(6.f)
		[
			SNew(SWrapBox).UseAllottedSize(true)
			+ SWrapBox::Slot() [ Field(TEXT("블루프린트"), TAttribute<FText>::CreateLambda([this]() { return T(BlueprintName); }),
				[this](const FString& V) { OpenBlueprint(V); }, 260.f) ]
			+ SWrapBox::Slot() [ Button(TEXT("에디터로"), TEXT("블루프린트 에디터(고른 노드가 있으면 그 노드로)"), [this]()
			{
				if (Blueprint.IsValid())
				{
					ForgeOps::Run(TEXT("BP.Open"), { Blueprint->GetPathName(), SelectedNode.IsValid() ? ForgeOps::NodeId(Blueprint.Get(), SelectedNode.Get()).Left(ForgeOps::NodeId(Blueprint.Get(), SelectedNode.Get()).Find(TEXT(" "))) : FString() });
				}
			}) ]
			+ SWrapBox::Slot() [ Button(TEXT("컴파일"), TEXT(""), [this]() { if (Blueprint.IsValid()) { ForgeOps::Run(TEXT("BP.Compile"), { Blueprint->GetPathName() }); } }) ]
			+ SWrapBox::Slot() [ Button(TEXT("저장"), TEXT(""), [this]() { if (Blueprint.IsValid()) { ForgeOps::Run(TEXT("BP.Save"), { Blueprint->GetPathName() }); } }) ]
		]
		+ SVerticalBox::Slot().FillHeight(1.f)
		[
			SNew(SSplitter)
			+ SSplitter::Slot().Value(0.45f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(6.f, 0.f, 6.f, 4.f)
				[
					SNew(STextBlock).Text(FForgeLang::Text(TEXT("클래스 기본값 — 여기서 고친 값은 블루프린트에 저장된다"))).ColorAndOpacity(FSlateColor::UseSubduedForeground())
				]
				+ SVerticalBox::Slot().FillHeight(1.f) [ Details.ToSharedRef() ]
			]
			+ SSplitter::Slot().Value(0.55f)
			[
				SNew(SSplitter).Orientation(Orient_Vertical)
				+ SSplitter::Slot().Value(0.6f)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().Padding(6.f, 0.f, 6.f, 4.f)
					[
						Field(TEXT("노드 거르기"), TAttribute<FText>::CreateLambda([this]() { return T(NodeFilter); }),
							[this](const FString& V) { NodeFilter = V; RefreshNodes(); }, 200.f)
					]
					+ SVerticalBox::Slot().FillHeight(1.f)
					[
						SAssignNew(NodeList, SListView<TSharedPtr<FNodeItem>>)
						.ListItemsSource(&Nodes)
						.OnGenerateRow_Lambda([](TSharedPtr<FNodeItem> Item, const TSharedRef<STableViewBase>& Owner)
						{
							return SNew(STableRow<TSharedPtr<FNodeItem>>, Owner).Padding(FMargin(6.f, 2.f)) [ SNew(STextBlock).Text(T(Item->Label)) ];
						})
						.OnSelectionChanged_Lambda([this](TSharedPtr<FNodeItem> Item, ESelectInfo::Type) { ShowPins(Item); })
						.OnMouseButtonDoubleClick_Lambda([this](TSharedPtr<FNodeItem> Item)
						{
							if (Item.IsValid() && Item->Node.IsValid())
							{
								FKismetEditorUtilities::BringKismetToFocusAttentionOnObject(Item->Node.Get());
							}
						})
					]
				]
				+ SSplitter::Slot().Value(0.4f)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().Padding(6.f, 4.f)
					[
						SNew(STextBlock).Text(FForgeLang::Text(TEXT("고른 노드의 입력 핀 — 값을 고치고 Enter면 컴파일까지"))).ColorAndOpacity(FSlateColor::UseSubduedForeground())
					]
					+ SVerticalBox::Slot().FillHeight(1.f)
					[
						SAssignNew(PinList, SListView<TSharedPtr<FPinItem>>)
						.ListItemsSource(&Pins)
						.OnGenerateRow_Lambda([this](TSharedPtr<FPinItem> Item, const TSharedRef<STableViewBase>& Owner)
						{
							UEdGraphPin* Pin = Item->Pin;
							const bool bLinked = Pin && Pin->LinkedTo.Num() > 0;
							return SNew(STableRow<TSharedPtr<FPinItem>>, Owner).Padding(FMargin(6.f, 1.f))
							[
								SNew(SHorizontalBox)
								+ SHorizontalBox::Slot().FillWidth(0.4f).VAlign(VAlign_Center) [ SNew(STextBlock).Text(T(Item->Name)) ]
								+ SHorizontalBox::Slot().FillWidth(0.6f)
								[
									bLinked
									? StaticCastSharedRef<SWidget>(SNew(STextBlock).Text(FForgeLang::Text(TEXT("(이어짐)"))).ColorAndOpacity(FSlateColor::UseSubduedForeground()))
									: StaticCastSharedRef<SWidget>(SNew(SEditableTextBox)
										.Text(T(ForgeOps::PinDefaultText(Pin)))
										.OnTextCommitted_Lambda([this, Pin](const FText& Text, ETextCommit::Type Commit)
										{
											FString Error;
											if (Commit == ETextCommit::OnEnter && Blueprint.IsValid() && !ForgeOps::SetPinDefault(Blueprint.Get(), Pin, Text.ToString(), Error))
											{
												ForgeOps::Warn(Error);
											}
										}))
								]
							];
						})
					]
				]
			]
		]
	];
}

void SForgeBlueprintTab::OpenBlueprint(const FString& Name)
{
	BlueprintName = Name;
	Blueprint = ForgeOps::LoadBlueprint(Name);
	if (!Blueprint.IsValid())
	{
		ForgeOps::Warn(FString::Printf(TEXT("블루프린트 없음: %s"), *Name));
		Details->SetObject(nullptr);
		Nodes.Reset();
		NodeList->RequestListRefresh();
		return;
	}
	BlueprintName = Blueprint->GetName();
	Details->SetObject(ForgeOps::EditTargetOf(Blueprint.Get()));
	RefreshNodes();
}

void SForgeBlueprintTab::RefreshNodes()
{
	Nodes.Reset();
	int32 Index = 0;
	for (UEdGraph* Graph : ForgeOps::GetGraphs(Blueprint.Get()))
	{
		for (UEdGraphNode* Node : Graph->Nodes)
		{
			const FString Title = Node->GetNodeTitle(ENodeTitleType::ListView).ToString();
			const FString Label = FString::Printf(TEXT("#%d  [%s]  %s"), Index++, *Graph->GetName(), *Title);
			if (NodeFilter.IsEmpty() || Label.Contains(NodeFilter))
			{
				Nodes.Add(MakeShared<FNodeItem>(FNodeItem{ Node, Label }));
			}
		}
	}
	NodeList->RequestListRefresh();
	ShowPins(nullptr);
}

void SForgeBlueprintTab::ShowPins(TSharedPtr<FNodeItem> Item)
{
	Pins.Reset();
	SelectedNode = Item.IsValid() ? Item->Node : nullptr;
	if (UEdGraphNode* Node = SelectedNode.Get())
	{
		for (UEdGraphPin* Pin : Node->Pins)
		{
			if (Pin && !Pin->bHidden && Pin->Direction == EGPD_Input && Pin->PinType.PinCategory != UEdGraphSchema_K2::PC_Exec)
			{
				Pins.Add(MakeShared<FPinItem>(FPinItem{ Pin, Pin->GetDisplayName().IsEmpty() ? Pin->PinName.ToString() : Pin->GetDisplayName().ToString() }));
			}
		}
	}
	PinList->RequestListRefresh();
}

// ============================================================================ 에셋

/** 칸마다 머리줄과 같은 너비 — 예전엔 줄이 제 칸 비율을 따로 가져 머리줄을 끌어도 줄이 안 따라왔고, 긴 폴더가 잘렸다. */
class SForgeAssetRowWidget : public SMultiColumnTableRow<TSharedPtr<FAssetData>>
{
public:
	SLATE_BEGIN_ARGS(SForgeAssetRowWidget) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs, const TSharedRef<STableViewBase>& Owner, TSharedPtr<FAssetData> InItem)
	{
		Item = InItem;
		SMultiColumnTableRow::Construct(FSuperRowType::FArguments().Padding(FMargin(0.f, 1.f)), Owner);
	}

	virtual TSharedRef<SWidget> GenerateWidgetForColumn(const FName& ColumnName) override
	{
		FString Text = Item->AssetName.ToString();
		bool bSubdued = false;
		if (ColumnName == TEXT("Class"))
		{
			Text = Item->AssetClassPath.GetAssetName().ToString();
			bSubdued = true;
		}
		else if (ColumnName == TEXT("Path"))
		{
			Text = Item->PackagePath.ToString();
			bSubdued = true;
		}
		return SNew(SBox).Padding(FMargin(6.f, 1.f)).VAlign(VAlign_Center)
		[
			SNew(STextBlock)
			.Text(FText::FromString(Text))
			.ToolTipText(FText::FromString(Item->GetObjectPathString()))
			.OverflowPolicy(ETextOverflowPolicy::Ellipsis)
			.ColorAndOpacity(bSubdued ? FSlateColor::UseSubduedForeground() : FSlateColor::UseForeground())
		];
	}

private:
	TSharedPtr<FAssetData> Item;
};

void SForgeAssetTab::Construct(const FArguments& InArgs)
{
	Last = SharedThis(this);
	Details = MakeDetails();
	ChildSlot
	[
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(6.f)
		[
			SNew(SWrapBox).UseAllottedSize(true)
			+ SWrapBox::Slot() [ Field(TEXT("폴더"), TAttribute<FText>::CreateLambda([this]() { return T(Folder); }), [this](const FString& V) { Folder = V; Refresh(); }, 200.f) ]
			+ SWrapBox::Slot() [ Field(TEXT("종류"), TAttribute<FText>::CreateLambda([this]() { return T(ClassFilter); }), [this](const FString& V) { ClassFilter = V; Refresh(); }, 120.f) ]
			+ SWrapBox::Slot() [ Field(TEXT("이름"), TAttribute<FText>::CreateLambda([this]() { return T(NameFilter); }), [this](const FString& V) { NameFilter = V; Refresh(); }, 120.f) ]
			+ SWrapBox::Slot() [ PrimaryButton(TEXT("목록"), TEXT("폴더 · 종류 · 이름으로 거른 에셋"), [this]() { Refresh(); }) ]
			+ SWrapBox::Slot().VAlign(VAlign_Center)
			[
				SNew(STextBlock)
				.ColorAndOpacity(FSlateColor::UseSubduedForeground())
				.Text_Lambda([this]() { return T(FString::Printf(TEXT("  에셋 %d개"), Assets.Num())); })
			]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(6.f, 0.f, 6.f, 6.f)
		[
			SNew(SWrapBox).UseAllottedSize(true)
			+ SWrapBox::Slot() [ Field(TEXT("대상 경로"), TAttribute<FText>::CreateLambda([this]() { return T(TargetPath); }), [this](const FString& V) { TargetPath = V; }, 240.f) ]
			+ SWrapBox::Slot() [ Field(TEXT("만들 종류"), TAttribute<FText>::CreateLambda([this]() { return T(CreateClass); }), [this](const FString& V) { CreateClass = V; }, 160.f) ]
			+ SWrapBox::Slot() [ Button(TEXT("새로 만들기"), TEXT("만들 종류 · 대상 경로로"), [this]() { ForgeOps::Run(TEXT("Asset.Create"), { CreateClass, TargetPath }); Refresh(); }) ]
			+ SWrapBox::Slot() [ Button(TEXT("복제"), TEXT("고른 것을 대상 경로로"), [this]() { if (!SelectedPath().IsEmpty()) { ForgeOps::Run(TEXT("Asset.Duplicate"), { SelectedPath(), TargetPath }); Refresh(); } }) ]
			+ SWrapBox::Slot() [ Button(TEXT("옮기기"), TEXT("고른 것을 대상 경로로(참조도 따라 고친다)"), [this]() { if (!SelectedPath().IsEmpty()) { ForgeOps::Run(TEXT("Asset.Rename"), { SelectedPath(), TargetPath }); Refresh(); } }) ]
			+ SWrapBox::Slot() [ Button(TEXT("저장"), TEXT("고른 에셋을 저장"), [this]() { if (!SelectedPath().IsEmpty()) { ForgeOps::Run(TEXT("Asset.Save"), { SelectedPath() }); } }) ]
			+ SWrapBox::Slot() [ Button(TEXT("열기"), TEXT("에셋 에디터"), [this]() { if (!SelectedPath().IsEmpty()) { ForgeOps::Run(TEXT("Asset.Open"), { SelectedPath() }); } }) ]
			+ SWrapBox::Slot() [ Button(TEXT("참조"), TEXT("쓰는 곳 · 쓰는 것을 콘솔 탭에"), [this]() { if (!SelectedPath().IsEmpty()) { ForgeOps::Run(TEXT("Asset.Refs"), { SelectedPath() }); } }) ]
			// 지우기는 맨 끝에 떼어 빨갛게 — 저장 · 열기 사이에 같은 회색으로 있어 잘못 누르기 쉬웠다
			+ SWrapBox::Slot() [ DangerButton(TEXT("지우기"), TEXT("쓰는 곳이 있으면 거절한다"), [this]()
			{
				const FString Path = SelectedPath();
				if (!Path.IsEmpty() && FMessageDialog::Open(EAppMsgType::YesNo, T(FString::Printf(TEXT("%s 를 지웁니다. 계속할까요?"), *Path))) == EAppReturnType::Yes)
				{
					Details->SetObject(nullptr);
					ForgeOps::Run(TEXT("Asset.Delete"), { Path });
					Refresh();
				}
			}) ]
		]
		+ SVerticalBox::Slot().FillHeight(1.f)
		[
			SNew(SSplitter)
			+ SSplitter::Slot().Value(0.55f)
			[
				SAssignNew(AssetList, SListView<TSharedPtr<FAssetData>>)
				.ListItemsSource(&Assets)
				.HeaderRow(SNew(SHeaderRow)
					+ SHeaderRow::Column(TEXT("Name")).DefaultLabel(FForgeLang::Text(TEXT("이름"))).FillWidth(0.45f)
					+ SHeaderRow::Column(TEXT("Class")).DefaultLabel(FForgeLang::Text(TEXT("종류"))).FillWidth(0.25f)
					+ SHeaderRow::Column(TEXT("Path")).DefaultLabel(FForgeLang::Text(TEXT("폴더"))).FillWidth(0.3f))
				.OnGenerateRow_Lambda([](TSharedPtr<FAssetData> Item, const TSharedRef<STableViewBase>& Owner) -> TSharedRef<ITableRow>
				{
					return SNew(SForgeAssetRowWidget, Owner, Item);
				})
				.OnSelectionChanged_Lambda([this](TSharedPtr<FAssetData> Item, ESelectInfo::Type)
				{
					// 고를 때 비로소 연다 — 목록을 채우는 데는 이름만 있으면 된다.
					Details->SetObject(Item.IsValid() ? ForgeOps::EditTargetOf(Item->GetAsset()) : nullptr);
					if (Item.IsValid())
					{
						TargetPath = Item->PackageName.ToString();
					}
				})
			]
			// 아무것도 안 골랐을 때 안내 한 줄 — 빈 디테일 패널만 있으면 창 오른쪽 절반이 고장 난 것처럼 보였다
			+ SSplitter::Slot().Value(0.45f)
			[
				SNew(SOverlay)
				+ SOverlay::Slot() [ Details.ToSharedRef() ]
				+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
				[
					SNew(STextBlock)
					.AutoWrapText(true)
					.Justification(ETextJustify::Center)
					.Margin(FMargin(24.f, 0.f))
					.Text(T(TEXT("에셋을 고르면 모든 속성이 여기 뜬다")))
					.ColorAndOpacity(FSlateColor::UseSubduedForeground())
					.Visibility_Lambda([this]() { return Details->GetSelectedObjects().Num() > 0 ? EVisibility::Collapsed : EVisibility::HitTestInvisible; })
				]
			]
		]
	];
	Refresh();
}

void SForgeAssetTab::Refresh()
{
	Assets.Reset();
	IAssetRegistry& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
	TArray<FAssetData> Found;
	Registry.GetAssetsByPath(FName(*Folder), Found, true);
	for (const FAssetData& Asset : Found)
	{
		if ((!ClassFilter.IsEmpty() && !Asset.AssetClassPath.GetAssetName().ToString().Contains(ClassFilter))
			|| (!NameFilter.IsEmpty() && !Asset.AssetName.ToString().Contains(NameFilter)))
		{
			continue;
		}
		Assets.Add(MakeShared<FAssetData>(Asset));
		// 수만 개를 한 번에 그리면 창이 멈춘다 — 거르기로 좁히라는 뜻으로 자른다.
		if (Assets.Num() >= 2000)
		{
			ForgeOps::Warn(TEXT("2000개에서 잘랐다 — 폴더 · 종류 · 이름으로 좁힐 것"));
			break;
		}
	}
	Assets.Sort([](const TSharedPtr<FAssetData>& A, const TSharedPtr<FAssetData>& B) { return A->AssetName.LexicalLess(B->AssetName); });
	if (AssetList.IsValid())
	{
		AssetList->RequestListRefresh();
	}
}

FString SForgeAssetTab::SelectedPath() const
{
	const TArray<TSharedPtr<FAssetData>> Items = AssetList->GetSelectedItems();
	return Items.Num() > 0 ? Items[0]->PackageName.ToString() : FString();
}

// ============================================================================ 콘솔

/** 위젯 빌더 · 레벨 빌더 · 파이썬이 로그로만 말하는 것을 콘솔 탭에도. 게임 스레드에서 온 줄만(창은 게임 스레드에서만 만진다). */
class FForgeLogCapture : public FOutputDevice
{
public:
	explicit FForgeLogCapture(SForgeConsoleTab* InOwner) : Owner(InOwner) { GLog->AddOutputDevice(this); }
	virtual ~FForgeLogCapture() override { GLog->RemoveOutputDevice(this); }

	virtual void Serialize(const TCHAR* V, ELogVerbosity::Type Verbosity, const FName& Category) override
	{
		static const FName Wanted[] = { TEXT("LogWidgetBuilder"), TEXT("LogLevelBuilder"), TEXT("LogLevelBuilderCmd"), TEXT("LogPython"),
			TEXT("LogForgeData") };
		if (!IsInGameThread() || bInside)
		{
			return;
		}
		bool bWanted = Verbosity <= ELogVerbosity::Warning && Category != TEXT("LogForge");
		for (const FName& Name : Wanted)
		{
			bWanted |= Category == Name && Verbosity <= ELogVerbosity::Display;
		}
		// 게임 모듈의 로그(예: `LogMyGame`)는 설정에서 — 예전에는 한 게임의 이름이 여기 박혀 있었다.
		for (const FName& Name : GetDefault<UForgeSettings>()->ConsoleLogCategories)
		{
			bWanted |= Category == Name && Verbosity <= ELogVerbosity::Display;
		}
		if (bWanted)
		{
			TGuardValue<bool> Guard(bInside, true);
			Owner->AddLine(V, Verbosity <= ELogVerbosity::Warning);
		}
	}

private:
	SForgeConsoleTab* Owner;
	bool bInside = false;
};

TWeakPtr<SForgeConsoleTab> SForgeConsoleTab::Last;

void SForgeConsoleTab::PreviewInput(const FString& Text)
{
	Input->SetText(T(Text));
	UpdateSuggest(Text);
}

void SForgeConsoleTab::Construct(const FArguments& InArgs)
{
	Last = SharedThis(this);
	LogHandle = ForgeOps::OnLog().AddLambda([this](const FString& Message, bool bWarning) { AddLine(Message, bWarning); });
	Capture = MakeUnique<FForgeLogCapture>(this);
	// 친 명령은 에디터를 껐다 켜도 남는다 — 위 화살표로 어제 친 긴 BP.Nodes 줄을 다시 부른다.
	GConfig->GetArray(TEXT("Anvil"), TEXT("History"), History, GEditorPerProjectIni);

	ChildSlot
	[
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().FillHeight(1.f).Padding(6.f)
		[
			SAssignNew(LineList, SListView<TSharedPtr<FLine>>)
			.ListItemsSource(&Shown)
			.SelectionMode(ESelectionMode::Multi)
			.OnGenerateRow_Lambda([](TSharedPtr<FLine> Line, const TSharedRef<STableViewBase>& Owner)
			{
				return SNew(STableRow<TSharedPtr<FLine>>, Owner)
				[
					SNew(STextBlock).Text(T(Line->Text)).Font(FAppStyle::GetFontStyle("MonoFont"))
					.ColorAndOpacity(Line->bWarning ? WarnColor : FSlateColor::UseForeground())
				];
			})
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(6.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f)
			[
				SAssignNew(Input, SEditableTextBox)
				.HintText(FForgeLang::Text(TEXT("Forge.Help · WB.Help · LB.List · py 파일.py · 아무 콘솔 명령  —  Tab 자동 완성 · ↑↓ 기록")))
				.Font(FAppStyle::GetFontStyle("MonoFont"))
				.ClearKeyboardFocusOnCommit(false)
				.OnKeyDownHandler(this, &SForgeConsoleTab::OnInputKey)
				.OnTextChanged_Lambda([this](const FText& Text) { UpdateSuggest(Text.ToString()); })
				.OnTextCommitted_Lambda([this](const FText& Text, ETextCommit::Type Commit)
				{
					if (Commit == ETextCommit::OnEnter && !Text.IsEmpty())
					{
						Submit(Text.ToString());
					}
				})
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(4.f, 0.f, 0.f, 0.f)
			[
				SNew(SBox).WidthOverride(160.f)
				[
					SNew(SSearchBox)
					.HintText(FForgeLang::Text(TEXT("줄 거르기")))
					.OnTextChanged_Lambda([this](const FText& Text) { Filter = Text.ToString(); RefreshShown(); })
				]
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(4.f, 0.f, 0.f, 0.f) [ Button(TEXT("도움말"), TEXT(""), []() { ForgeOps::RunLine(TEXT("Forge.Help")); }) ]
			+ SHorizontalBox::Slot().AutoWidth() [ Button(TEXT("복사"), TEXT("고른 줄(없으면 전부)을 클립보드로"), [this]()
			{
				TArray<TSharedPtr<FLine>> Picked = LineList->GetSelectedItems();
				if (Picked.Num() == 0)
				{
					Picked = Lines;
				}
				FString Text;
				for (const TSharedPtr<FLine>& Line : Picked)
				{
					Text += Line->Text + LINE_TERMINATOR;
				}
				FPlatformApplicationMisc::ClipboardCopy(*Text);
			}) ]
			+ SHorizontalBox::Slot().AutoWidth() [ Button(TEXT("비우기"), TEXT(""), [this]() { Lines.Reset(); RefreshShown(); }) ]
		]
		// 친 앞머리로 시작하는 명령 — 무엇이 있는지 Help를 안 쳐도 보이게
		+ SVerticalBox::Slot().AutoHeight().Padding(8.f, 0.f, 8.f, 6.f)
		[
			SNew(STextBlock)
			.Font(FAppStyle::GetFontStyle("MonoFont"))
			.ColorAndOpacity(FSlateColor::UseSubduedForeground())
			.Visibility_Lambda([this]() { return Matches.Num() > 0 ? EVisibility::Visible : EVisibility::Collapsed; })
			.Text_Lambda([this]()
			{
				FString Text;
				for (int32 i = 0; i < Matches.Num() && i < 12; ++i)
				{
					Text += (i == MatchCursor ? TEXT("[") + Matches[i] + TEXT("]") : Matches[i]) + TEXT("   ");
				}
				if (Matches.Num() > 12)
				{
					Text += FString::Printf(TEXT("… +%d"), Matches.Num() - 12);
				}
				return T(Text);
			})
		]
	];
}

void SForgeConsoleTab::Submit(const FString& Text)
{
	History.Remove(Text);
	History.Add(Text);
	// 기록은 뒤쪽 200줄만 — 설정 파일이 끝없이 커지지 않게
	if (History.Num() > 200)
	{
		History.RemoveAt(0, History.Num() - 200);
	}
	GConfig->SetArray(TEXT("Anvil"), TEXT("History"), History, GEditorPerProjectIni);
	HistoryCursor = INDEX_NONE;
	Matches.Reset();
	ForgeOps::RunLine(Text);
	Input->SetText(FText::GetEmpty());
}

void SForgeConsoleTab::UpdateSuggest(const FString& Text)
{
	// Tab이 글을 넣을 때도 이 함수가 불린다 — 그때 후보를 다시 짜면 다음 Tab이 둘째 후보로 못 간다.
	if (bCompleting)
	{
		return;
	}
	MatchCursor = INDEX_NONE;
	Matches.Reset();
	MatchPrefix = Text.TrimStart();
	// 이름을 다 치고 인자로 넘어가면 후보는 거둔다
	if (MatchPrefix.Len() < 2 || MatchPrefix.Contains(TEXT(" ")))
	{
		return;
	}
	IConsoleManager::Get().ForEachConsoleObjectThatStartsWith(FConsoleObjectVisitor::CreateLambda([this](const TCHAR* Name, IConsoleObject*)
	{
		Matches.Add(Name);
	}), *MatchPrefix);
	// 자주 쓰는 작업대 명령이 엔진 변수보다 앞에
	Matches.Sort([](const FString& A, const FString& B)
	{
		const bool bA = A.StartsWith(TEXT("Forge.")) || A.StartsWith(TEXT("WB.")) || A.StartsWith(TEXT("LB."));
		const bool bB = B.StartsWith(TEXT("Forge.")) || B.StartsWith(TEXT("WB.")) || B.StartsWith(TEXT("LB."));
		return bA != bB ? bA : A < B;
	});
}

FReply SForgeConsoleTab::OnInputKey(const FGeometry& Geometry, const FKeyEvent& Key)
{
	auto Put = [this](const FString& Text)
	{
		TGuardValue<bool> Guard(bCompleting, true);
		Input->SetText(T(Text));
		// 끝으로 — 바로 이어 인자를 치게
		Input->GoTo(ETextLocation::EndOfDocument);
	};
	if (Key.GetKey() == EKeys::Tab && Matches.Num() > 0)
	{
		MatchCursor = (MatchCursor + (Key.IsShiftDown() ? Matches.Num() - 1 : 1)) % Matches.Num();
		Put(Matches[MatchCursor] + (Matches.Num() == 1 ? TEXT(" ") : TEXT("")));
		return FReply::Handled();
	}
	if ((Key.GetKey() == EKeys::Up || Key.GetKey() == EKeys::Down) && History.Num() > 0)
	{
		if (Key.GetKey() == EKeys::Up)
		{
			HistoryCursor = HistoryCursor == INDEX_NONE ? History.Num() - 1 : FMath::Max(0, HistoryCursor - 1);
		}
		else if (HistoryCursor != INDEX_NONE)
		{
			HistoryCursor = HistoryCursor + 1 >= History.Num() ? INDEX_NONE : HistoryCursor + 1;
		}
		Matches.Reset();
		Put(HistoryCursor == INDEX_NONE ? FString() : History[HistoryCursor]);
		return FReply::Handled();
	}
	if (Key.GetKey() == EKeys::Escape && (Matches.Num() > 0 || !Input->GetText().IsEmpty()))
	{
		Matches.Reset();
		HistoryCursor = INDEX_NONE;
		Put(FString());
		return FReply::Handled();
	}
	return FReply::Unhandled();
}

void SForgeConsoleTab::RefreshShown()
{
	Shown.Reset();
	for (const TSharedPtr<FLine>& Line : Lines)
	{
		if (Filter.IsEmpty() || Line->Text.Contains(Filter))
		{
			Shown.Add(Line);
		}
	}
	if (LineList.IsValid())
	{
		LineList->RequestListRefresh();
		LineList->ScrollToBottom();
	}
}

SForgeConsoleTab::~SForgeConsoleTab()
{
	ForgeOps::OnLog().Remove(LogHandle);
	Capture.Reset();
}

void SForgeConsoleTab::AddLine(const FString& Text, bool bWarning)
{
	Lines.Add(MakeShared<FLine>(FLine{ Text, bWarning }));
	// 오래 켜 두면 줄이 끝없이 쌓인다 — 뒤쪽 3000줄만.
	if (Lines.Num() > 3000)
	{
		Lines.RemoveAt(0, Lines.Num() - 3000);
		RefreshShown();
		return;
	}
	if (Filter.IsEmpty() || Text.Contains(Filter))
	{
		Shown.Add(Lines.Last());
	}
	if (LineList.IsValid())
	{
		LineList->RequestListRefresh();
		LineList->ScrollToBottom();
	}
}

#undef LOCTEXT_NAMESPACE
