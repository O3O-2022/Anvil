#include "WidgetBuilderEditorPrivate.h"

#define LOCTEXT_NAMESPACE "WidgetBuilder"

namespace WB
{

	/** 세로 상자에 넣고 여백 · 채움을 준다. */
	void AddToBox(UPanelWidget* Box, UWidget* Child, bool bFill, const FMargin& Padding)
	{
		if (!Box || !Child)
		{
			return;
		}
		UPanelSlot* Slot = Box->AddChild(Child);
		// **크기를 스스로 정하는 위젯은 늘리지 않는다.** 아이콘은 24×24로 그리라고 해 놓고 칸을 꽉 채우면
		// 그 그림이 가로로 쭉 늘어난다 — 화면에 뜬금없는 색 막대가 생기던 이유다.
		const bool bFixedSize = Child->IsA<UImage>();
		if (UVerticalBoxSlot* BoxSlot = Cast<UVerticalBoxSlot>(Slot))
		{
			BoxSlot->SetPadding(Padding);
			if (bFixedSize)
			{
				BoxSlot->SetHorizontalAlignment(HAlign_Left);
			}
			if (bFill && !bFixedSize)
			{
				BoxSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
			}
		}
		else if (UHorizontalBoxSlot* RowSlot = Cast<UHorizontalBoxSlot>(Slot))
		{
			RowSlot->SetPadding(FMargin(4.f, 0.f));
			RowSlot->SetVerticalAlignment(VAlign_Center);
			if (bFill && !bFixedSize)
			{
				RowSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
			}
		}
	}

	/**
	 * **이 위젯의 루트는 무엇이어야 하나.**
	 *
	 * 캔버스는 자기 크기를 스스로 모른다(desired size 0). 그래서 **다른 위젯 안에 들어가는** 위젯(목록 줄 · HUD 조각)의
	 * 루트를 캔버스로 두면 높이가 0이 되어 **한 자리에 겹쳐 쌓인다** — 줄마다 글자가 포개져 보이던 것이 이것이다.
	 *
	 * 캔버스가 필요한 경우는 둘뿐이다: 화면 전체를 차지하는 창이거나, 안의 위젯을 앵커로 직접 앉히는 경우.
	 */
	UClass* PickRootClass(UClass* Parent)
	{
		if (UClass* Explicit = ResolveClass(Meta(Parent, TEXT("WBRoot")), UPanelWidget::StaticClass()))
		{
			return Explicit;
		}
		const FString Layout = Meta(Parent, TEXT("WBLayout"));
		if (Layout == TEXT("Screen") || Layout == TEXT("Panel"))
		{
			return UCanvasPanel::StaticClass();
		}
		// 안의 위젯을 앵커로 직접 앉히는 위젯(조준선 · 표식)은 캔버스라야 그 자리가 의미를 갖는다.
		for (const FObjectProperty* Prop : BindProperties(Parent))
		{
			if (!Meta(Prop, TEXT("WBAnchor")).IsEmpty() || !Meta(Prop, TEXT("WBPos")).IsEmpty())
			{
				return UCanvasPanel::StaticClass();
			}
		}
		// 나머지는 내용에 맞춰 커지는 상자. 부모가 어디에 놓든 제 높이를 갖는다.
		return Layout == TEXT("Row") ? UHorizontalBox::StaticClass() : UVerticalBox::StaticClass();
	}

	/** 창 틀을 짠다. `WBLayout`: `Panel`(제목 + 스크롤 + 버튼 줄) · `Screen`(위 · 왼 · 가운데 · 오른 · 아래) · 없으면 세로 쌓기. */
	/** 뒤 흐림 세기. 클래스가 `WBBlur`로 정하면 그 값, 없으면 테마 기본(0이면 흐리지 않는다). */
	float BlurStrength(const UClass* Parent)
	{
		const FString Hint = Meta(Parent, TEXT("WBBlur"));
		return Hint.IsEmpty() ? GTheme.Blur : FCString::Atof(*Hint);
	}

	FAutoFrame BuildFrame(UWidgetBlueprint* Blueprint, UPanelWidget* RootPanel, UClass* Parent)
	{
		UWidgetTree* Tree = Blueprint->WidgetTree;
		FAutoFrame Frame;
		const FString Layout = Meta(Parent, TEXT("WBLayout"));
		const FString SizeText = Meta(Parent, TEXT("WBSize"));
		const FString Title = Meta(Parent, TEXT("WBTitle"));

		if (Layout == TEXT("Screen"))
		{
			// 화면을 다 쓰는 편집기 · 창: 위 도구줄 / 가운데(왼 · 빈 화면 · 오른) / 아래 상태줄.
			// 화면 가장자리에 UI가 바짝 붙으면 TV · 노트북에서 잘린다. 안전 영역을 한 겹 깔고 그 안에 짠다.
			USafeZone* Safe = NewFramePart<USafeZone>(Tree, TEXT("AutoSafe"));
			Attach(RootPanel, Safe, INDEX_NONE);
			ApplyPlacement(Safe, TEXT("Fill"), FString(), FString(), FString());
			UVerticalBox* Screen = NewFramePart<UVerticalBox>(Tree, TEXT("AutoScreen"));
			Safe->AddChild(Screen);

			UHorizontalBox* Top = NewFramePart<UHorizontalBox>(Tree, TEXT("AutoTop"));
			AddToBox(Screen, Top, false, FMargin(8.f));
			UHorizontalBox* Middle = NewFramePart<UHorizontalBox>(Tree, TEXT("AutoMiddle"));
			AddToBox(Screen, Middle, true, FMargin(8.f, 0.f));
			UHorizontalBox* Bottom = NewFramePart<UHorizontalBox>(Tree, TEXT("AutoBottom"));
			AddToBox(Screen, Bottom, false, FMargin(8.f));

			auto Side = [&](const FString& Name, float Width) -> UPanelWidget*
			{
				USizeBox* Box = NewFramePart<USizeBox>(Tree, *Name);
				Box->SetWidthOverride(Width);
				UBorder* Back = NewFramePart<UBorder>(Tree, *(Name + TEXT("Back")));
				StyleBorder(Back, TEXT("Card"));
				Back->SetPadding(FMargin(14.f, 12.f));
				Box->AddChild(Back);
				UVerticalBox* Column = NewFramePart<UVerticalBox>(Tree, *(Name + TEXT("Column")));
				Back->AddChild(Column);
				AddToBox(Middle, Box, false);
				return Column;
			};
			Frame.Regions.Add(TEXT("Top"), Top);
			Frame.Regions.Add(TEXT("Left"), Side(TEXT("AutoLeft"), 380.f));
			UVerticalBox* Center = NewFramePart<UVerticalBox>(Tree, TEXT("AutoCenter"));
			AddToBox(Middle, Center, true);
			Frame.Regions.Add(TEXT("Center"), Center);
			Frame.Regions.Add(TEXT("Right"), Side(TEXT("AutoRight"), 440.f));
			Frame.Regions.Add(TEXT("Bottom"), Bottom);
			Frame.Body = Center;
			Frame.Buttons = Bottom;
			return Frame;
		}

		if (Layout == TEXT("Panel"))
		{
			// 창: 크기 상자 → 배경 테두리 → [제목 · 스크롤 내용 · 버튼 줄].
			USizeBox* Size = NewFramePart<USizeBox>(Tree, TEXT("AutoSize"));
			const TArray<float> Numbers2 = Numbers(SizeText);
			if (Numbers2.Num() == 2)
			{
				Size->SetWidthOverride(Numbers2[0]);
				Size->SetHeightOverride(Numbers2[1]);
			}
			else
			{
				Size->SetWidthOverride(760.f);
			}
			Attach(RootPanel, Size, INDEX_NONE);
			ApplyPlacement(Size, Meta(Parent, TEXT("WBAnchor")), Meta(Parent, TEXT("WBPos")), FString(), Meta(Parent, TEXT("WBAlign")));

			// 창 뒤는 흐리게. 반투명 검은 판만 깔면 뒤의 전장이 그대로 비쳐 글자가 안 읽힌다.
			UBackgroundBlur* Blur = NewFramePart<UBackgroundBlur>(Tree, TEXT("AutoBlur"));
			Blur->SetBlurStrength(BlurStrength(Parent));
			Blur->SetApplyAlphaToBlur(true);
			Blur->SetLowQualityFallbackBrush(RoundedBrush(GTheme.Background, GTheme.Radius * 1.5f));
			Size->AddChild(Blur);

			UBorder* Back = NewFramePart<UBorder>(Tree, TEXT("AutoBack"));
			StyleBorder(Back, TEXT("Panel"));
			Blur->AddChild(Back);
			UVerticalBox* Column = NewFramePart<UVerticalBox>(Tree, TEXT("AutoColumn"));
			Back->AddChild(Column);
			if (!Title.IsEmpty())
			{
				UTextBlock* TitleText = NewFramePart<UTextBlock>(Tree, TEXT("AutoTitle"));
				TitleText->SetText(FText::FromString(Title));
				StyleText(TitleText, TEXT("Title"));
				AddToBox(Column, TitleText, false, FMargin(0.f, 0.f, 0.f, 10.f));
				// 제목과 본문 사이 가는 선 하나로 '창'처럼 보인다.
				UImage* Rule = NewFramePart<UImage>(Tree, TEXT("AutoTitleLine"));
				ApplyStyle(Rule, TEXT("Separator"));
				AddToBox(Column, Rule, false, FMargin(0.f, 0.f, 0.f, 14.f));
			}
			UScrollBox* Scroll = NewFramePart<UScrollBox>(Tree, TEXT("AutoScroll"));
			AddToBox(Column, Scroll, true);
			UVerticalBox* Body = NewFramePart<UVerticalBox>(Tree, TEXT("AutoBody"));
			Scroll->AddChild(Body);
			UImage* FootRule = NewFramePart<UImage>(Tree, TEXT("AutoFootLine"));
			ApplyStyle(FootRule, TEXT("Separator"));
			AddToBox(Column, FootRule, false, FMargin(0.f, 14.f, 0.f, 0.f));
			UHorizontalBox* Buttons = NewFramePart<UHorizontalBox>(Tree, TEXT("AutoButtons"));
			AddToBox(Column, Buttons, false, FMargin(0.f, 14.f, 0.f, 0.f));
			Frame.Body = Body;
			Frame.Buttons = Buttons;
			return Frame;
		}

		const bool bBack = Meta(Parent, TEXT("WBBack")) == TEXT("1");
		UPanelWidget* Holder = RootPanel;
		if (bBack)
		{
			// HUD 조각이 밝은 배경 위에서도 읽히게 흐린 카드를 깐다.
			UBorder* Back = NewFramePart<UBorder>(Tree, TEXT("AutoBack"));
			StyleBorder(Back, TEXT("Card"));
			UWidget* Outer = Back;
			if (const float Strength = BlurStrength(Parent); Strength > 0.f)
			{
				UBackgroundBlur* Blur = NewFramePart<UBackgroundBlur>(Tree, TEXT("AutoBlur"));
				Blur->SetBlurStrength(Strength);
				Blur->SetApplyAlphaToBlur(true);
				Blur->SetLowQualityFallbackBrush(RoundedBrush(FLinearColor(0.f, 0.f, 0.f, 0.5f), GTheme.Radius));
				Blur->AddChild(Back);
				Outer = Blur;
			}
			// 최소 너비만 준다(`WBSize`의 0은 자동). 고정하면 한글이 잘리고, 아예 없으면 조각마다 폭이 들쭉날쭉하다.
			const TArray<float> Wanted = Numbers(Meta(Parent, TEXT("WBSize")));
			if (Wanted.Num() == 2 && (Wanted[0] > 0.f || Wanted[1] > 0.f))
			{
				USizeBox* MinBox = NewFramePart<USizeBox>(Tree, TEXT("AutoMinSize"));
				if (Wanted[0] > 0.f)
				{
					MinBox->SetMinDesiredWidth(Wanted[0]);
				}
				if (Wanted[1] > 0.f)
				{
					MinBox->SetMinDesiredHeight(Wanted[1]);
				}
				MinBox->AddChild(Outer);
				Outer = MinBox;
			}
			Attach(RootPanel, Outer, INDEX_NONE);
			ApplyPlacement(Outer, Meta(Parent, TEXT("WBAnchor")), Meta(Parent, TEXT("WBPos")), FString(), Meta(Parent, TEXT("WBAlign")));
			Holder = Back;
		}

		if (Layout == TEXT("Row"))
		{
			// 목록 줄처럼 가로로 늘어놓는 것.
			UHorizontalBox* Row = NewFramePart<UHorizontalBox>(Tree, TEXT("AutoLayout"));
			Holder->AddChild(Row);
			if (!bBack)
			{
				ApplyPlacement(Row, Meta(Parent, TEXT("WBAnchor")), Meta(Parent, TEXT("WBPos")), SizeText, Meta(Parent, TEXT("WBAlign")));
			}
			Frame.Body = Row;
			Frame.Buttons = Row;
			return Frame;
		}

		// 기본: HUD 조각처럼 작은 세로 쌓기.
		UVerticalBox* Box = NewFramePart<UVerticalBox>(Tree, TEXT("AutoLayout"));
		Holder->AddChild(Box);
		if (!bBack)
		{
			ApplyPlacement(Box, Meta(Parent, TEXT("WBAnchor")), Meta(Parent, TEXT("WBPos")), Meta(Parent, TEXT("WBSize")), Meta(Parent, TEXT("WBAlign")));
		}
		Frame.Body = Box;
		Frame.Buttons = Box;
		return Frame;
	}

	/** 항목 하나를 틀에 넣는다: 버튼은 버튼 줄, 목록은 스크롤 + 채움, 라벨이 있으면 `[이름][값]` 한 줄. */
	void PlaceField(UWidgetBlueprint* Blueprint, FAutoFrame& Frame, FObjectProperty* Prop, UWidget* Widget)
	{
		UWidgetTree* Tree = Blueprint->WidgetTree;
		const FString SlotName = Meta(Prop, TEXT("WBSlot"));
		UPanelWidget* Into = Frame.Body;
		if (!SlotName.IsEmpty())
		{
			if (UPanelWidget** Region = Frame.Regions.Find(SlotName))
			{
				Into = *Region;
			}
		}
		else if (Widget->IsA<UButton>() && Frame.Buttons && Meta(Prop, TEXT("WBRow")) != TEXT("Body"))
		{
			Into = Frame.Buttons;
		}
		if (!Into)
		{
			return;
		}
		// 같은 `WBRow` 이름끼리 한 가로 줄에 모은다(티켓 줄 · 탄약 줄 …).
		const FString RowName = Meta(Prop, TEXT("WBRow"));
		if (!RowName.IsEmpty() && RowName != TEXT("Body"))
		{
			const FString RowWidgetName = TEXT("AutoRow_") + RowName;
			UPanelWidget* Row = Cast<UPanelWidget>(Tree->FindWidget(FName(*RowWidgetName)));
			if (!Row)
			{
				UHorizontalBox* NewRow = NewFramePart<UHorizontalBox>(Tree, *RowWidgetName);
				AddToBox(Into, NewRow, false);
				Row = NewRow;
			}
			Into = Row;
		}

		// 목록 · 줄이 들어갈 자리는 스크롤 안에 넣고 남는 공간을 채운다.
		const FString Name = Prop->GetName();
		const bool bList = Widget->IsA<UPanelWidget>()
			&& (Name.Contains(TEXT("Container")) || Name.Contains(TEXT("List")) || Name.Contains(TEXT("Rows")) || Meta(Prop, TEXT("WBScroll")) == TEXT("1"));
		if (bList && !Widget->IsA<UScrollBox>())
		{
			UScrollBox* Scroll = NewFramePart<UScrollBox>(Tree, TEXT("AutoListScroll"));
			AddToBox(Into, Scroll, true);
			Scroll->AddChild(Widget);
			return;
		}

		const FString Label = Meta(Prop, TEXT("WBLabel"));
		if (!Label.IsEmpty())
		{
			UHorizontalBox* Row = NewFramePart<UHorizontalBox>(Tree, TEXT("AutoRow"));
			AddToBox(Into, Row, false);
			USizeBox* LabelBox = NewFramePart<USizeBox>(Tree, TEXT("AutoLabelBox"));
			LabelBox->SetWidthOverride(220.f);
			UTextBlock* LabelText = NewFramePart<UTextBlock>(Tree, TEXT("AutoLabel"));
			LabelText->SetText(FText::FromString(Label));
			LabelText->SetFont(UiFontInfo(18, false));
			LabelBox->AddChild(LabelText);
			AddToBox(Row, LabelBox, false);
			AddToBox(Row, Widget, true);
			return;
		}
		AddToBox(Into, Widget, Widget->IsA<UPanelWidget>() || Widget->IsA<UScrollBox>());
	}

	/**
	 * **버튼 안에 여러 위젯을 담을 자리를 만든다.**
	 *
	 * 버튼은 아이를 하나만 담는다. 그래서 줄 전체를 버튼으로 쓰려면 안에 가로 상자를 하나 깔아야 한다.
	 * 이때 `Decorate`가 붙여 둔 이름표(`…_Label`)는 뺀다 — 안에 진짜 내용이 들어오는데 이름표까지 있으면
	 * 줄마다 정체불명의 단어가 하나씩 더 붙는다.
	 */
	UPanelWidget* MakeButtonContent(UWidgetTree* Tree, UButton* Button)
	{
		if (!Button)
		{
			return nullptr;
		}
		const FName BoxName(*(Button->GetName() + TEXT("_Box")));
		if (UPanelWidget* Existing = Cast<UPanelWidget>(Tree->FindWidget(BoxName)))
		{
			return Existing;
		}
		// 자동 이름표를 치운다.
		while (Button->GetChildrenCount() > 0)
		{
			UWidget* Child = Button->GetChildAt(0);
			if (Child && Child->GetName().Contains(TEXT("_Label")))
			{
				Discard(Tree, Child);
				continue;
			}
			// 이름표가 아닌 것이 이미 들어 있으면 그것이 내용이다.
			if (UPanelWidget* Panel = Cast<UPanelWidget>(Child))
			{
				return Panel;
			}
			break;
		}
		UHorizontalBox* Box = NewFramePart<UHorizontalBox>(Tree, *BoxName.ToString());
		Button->AddChild(Box);
		return Box;
	}

	/** 그 안에 있는 첫 글자 위젯(버튼 안의 이름표를 찾을 때). */
	UTextBlock* FindLabelIn(UWidget* Widget)
	{
		if (UTextBlock* Text = Cast<UTextBlock>(Widget))
		{
			return Text;
		}
		if (UPanelWidget* Panel = Cast<UPanelWidget>(Widget))
		{
			const int32 Count = Panel->GetChildrenCount();
			for (int32 Index = 0; Index < Count; ++Index)
			{
				if (UTextBlock* Found = FindLabelIn(Panel->GetChildAt(Index)))
				{
					return Found;
				}
			}
		}
		return nullptr;
	}

	/**
	 * **버튼에 글자를 넣는다.**
	 *
	 * 버튼은 글자를 스스로 갖지 않고 안에 `UTextBlock`을 하나 담는다. 그래서 명세의 `text=`를 버튼에
	 * 안 이어 주면 버튼 글자는 영영 바인드 이름에서 뽑은 영어(`SaveButton` → `Save`)로 남는다 —
	 * 화면은 전부 한국어인데 **누르는 것만 영어**이던 이유가 이것이었다.
	 */
	/**
	 * **번역할 수 있는 글자** — 이름표(네임스페이스 `UI.<위젯 블루프린트>` · 키 = 위젯 이름)를 붙인다. `FText::FromString`은 "문자열로
	 * 만든 글자"라 번역 모으기(GatherText)가 건너뛰어, 배치 파일에 적은 글자가 어떤 언어에서도 한국어로 남았다.
	 * **키는 글자 자체** — 위젯 이름(`L_Header_13`)으로 두었더니 배치를 다시 짜거나 한 줄을 더할 때마다 자동 이름의 번호가 밀려 키가 바뀌고, 구워 둔
	 * 번역이 안 맞아 한국어로 나왔다(대기열 364 — 영어판 출격 화면의 `판 길이`). 같은 창 안의 같은 글자는 한 번역을 나눠 쓴다.
	 */
	FText LocalizableText(const UWidget* Widget, const FString& Literal)
	{
		const UWidgetBlueprint* Owner = Widget ? Widget->GetTypedOuter<UWidgetBlueprint>() : nullptr;
		const FString Namespace = FString::Printf(TEXT("UI.%s"), Owner ? *Owner->GetName() : TEXT("Widget"));
		return FText::ChangeKey(FTextKey(Namespace), FTextKey(Literal), FText::FromString(Literal));
	}

	void SetButtonLabel(UButton* Button, const FString& Label)
	{
		if (!Button)
		{
			return;
		}
		UTextBlock* Text = FindLabelIn(Button);
		if (!Text)
		{
			UWidgetTree* Tree = Button->GetTypedOuter<UWidgetTree>();
			if (!Tree)
			{
				return;
			}
			Text = NewFramePart<UTextBlock>(Tree, *(Button->GetName() + TEXT("_Label")));
			Text->SetFont(UiFontInfo(16, true));
			Text->SetColorAndOpacity(FSlateColor(GTheme.Text));
			Button->AddChild(Text);
		}
		Text->SetText(LocalizableText(Text, Label));
	}

	/** 힌트대로 위젯을 붙인다: `WBParent` 안 · `WBAnchor` 자리 · 틀(버튼 줄 · 스크롤 · 라벨 줄). */
	bool PlaceBound(UWidgetBlueprint* Blueprint, FAutoFrame& Frame, UPanelWidget* RootPanel, FObjectProperty* Prop, UWidget* Widget,
	                const TArray<TPair<FObjectProperty*, UWidget*>>& Pending)
	{
		UWidgetTree* Tree = Blueprint->WidgetTree;
		if (!Widget || Widget->GetParent())
		{
			return false;
		}
		const FString ParentName = Meta(Prop, TEXT("WBParent"));
		const FString Anchor = Meta(Prop, TEXT("WBAnchor"));
		if (!ParentName.IsEmpty())
		{
			UPanelWidget* Named = Cast<UPanelWidget>(Tree->FindWidget(FName(*ParentName)));
			if (!Named)
			{
				// 부모도 이번에 만든 것일 수 있다(아직 트리 밖).
				for (const TPair<FObjectProperty*, UWidget*>& Other : Pending)
				{
					if (Other.Value && Other.Value->GetFName() == FName(*ParentName))
					{
						Named = Cast<UPanelWidget>(Other.Value);
						break;
					}
				}
			}
			// **버튼을 부모로 지정할 수 있어야 한다.** 목록 줄은 "줄 전체가 버튼"이라야 누르기 쉽다.
			// 버튼은 아이를 하나만 담으므로 안에 가로 상자를 하나 깔고, 자동으로 붙인 이름표는 뺀다.
			if (UButton* ParentButton = Cast<UButton>(Named))
			{
				Named = MakeButtonContent(Tree, ParentButton);
			}
			if (Named && Attach(Named, Widget, INDEX_NONE))
			{
				ApplyPlacement(Widget, Anchor, Meta(Prop, TEXT("WBPos")), Meta(Prop, TEXT("WBSize")), Meta(Prop, TEXT("WBAlign")));
				return true;
			}
		}
		else if (!Anchor.IsEmpty())
		{
			if (Attach(RootPanel, Widget, INDEX_NONE))
			{
				ApplyPlacement(Widget, Anchor, Meta(Prop, TEXT("WBPos")), Meta(Prop, TEXT("WBSize")), Meta(Prop, TEXT("WBAlign")));
				return true;
			}
		}
		else
		{
			PlaceField(Blueprint, Frame, Prop, Widget);
			if (Widget->GetParent())
			{
				// 크기 힌트가 있으면 상자로 감싸 강제한다.
				const TArray<float> Size = Numbers(Meta(Prop, TEXT("WBSize")));
				if (Size.Num() == 2 && !Widget->Slot->IsA<UCanvasPanelSlot>())
				{
					if (USizeBox* Box = NewFramePart<USizeBox>(Tree, TEXT("AutoFieldBox")))
					{
						int32 Index = INDEX_NONE;
						if (UPanelWidget* Holder = UWidgetTree::FindWidgetParent(Widget, Index))
						{
							Widget->RemoveFromParent();
							Box->SetWidthOverride(Size[0]);
							Box->SetHeightOverride(Size[1]);
							Box->AddChild(Widget);
							Holder->InsertChildAt(FMath::Max(0, Index), Box);
						}
					}
				}
				return true;
			}
		}
		return false;
	}

	/** 루트를 갈아 끼우면서 잠시 떼어 둔 위젯. 아래에서 이름 붙은 것만 골라 다시 담는다. */
	TArray<UWidget*> OrphanedByRootSwap;

	/** 앞서 짜 둔 틀을 이름으로 다시 찾는다(다시 돌려도 같은 자리에 넣게). */
	FAutoFrame FindFrame(UWidgetTree* Tree)
	{
		FAutoFrame Frame;
		auto Find = [Tree](const TCHAR* Name) { return Cast<UPanelWidget>(Tree->FindWidget(FName(Name))); };
		if (UPanelWidget* Body = Find(TEXT("AutoBody")))
		{
			Frame.Body = Body;
			Frame.Buttons = Find(TEXT("AutoButtons"));
		}
		else if (UPanelWidget* Center = Find(TEXT("AutoCenter")))
		{
			Frame.Body = Center;
			Frame.Buttons = Find(TEXT("AutoBottom"));
			Frame.Regions.Add(TEXT("Top"), Find(TEXT("AutoTop")));
			Frame.Regions.Add(TEXT("Left"), Find(TEXT("AutoLeftColumn")));
			Frame.Regions.Add(TEXT("Center"), Center);
			Frame.Regions.Add(TEXT("Right"), Find(TEXT("AutoRightColumn")));
			Frame.Regions.Add(TEXT("Bottom"), Find(TEXT("AutoBottom")));
		}
		else if (UPanelWidget* Stack = Find(TEXT("AutoLayout")))
		{
			Frame.Body = Stack;
			Frame.Buttons = Stack;
		}
		return Frame;
	}

	/**
	 * **겹쳐 쌓인 틀을 치운다.**
	 *
	 * 예전 빌더는 틀 조각 이름을 `MakeUniqueObjectName`으로 지어서, 돌 때마다 `AutoLayout_0` · `_1` · `_2`가 생기고
	 * 전부 같은 자리에 붙었다. 이름이 `_숫자`로 끝나는 틀 조각을 루트에서 찾아 버린다 — 첫 번째(번호 없는 것 또는
	 * 가장 낮은 번호)만 남긴다. 안에 이름 붙은 위젯이 들어 있으면 버리지 않는다(그 위젯을 같이 잃는다).
	 * @return 버린 개수
	 */
	int32 RemoveDuplicateFrames(UWidgetTree* Tree, UPanelWidget* RootPanel)
	{
		if (!Tree || !RootPanel)
		{
			return 0;
		}
		// 루트 바로 아래의 틀 조각만 본다. 틀은 늘 루트에 붙는다.
		TArray<UWidget*> Children;
		for (int32 Index = 0; Index < RootPanel->GetChildrenCount(); ++Index)
		{
			Children.Add(RootPanel->GetChildAt(Index));
		}

		TSet<FString> SeenBase;
		int32 Removed = 0;
		for (UWidget* Child : Children)
		{
			if (!Child || !Child->GetName().StartsWith(TEXT("Auto")))
			{
				continue;
			}
			// `AutoLayout_2` → `AutoLayout`. 번호가 없으면 이름 그대로.
			FString Base = Child->GetName();
			int32 Underscore = INDEX_NONE;
			if (Base.FindLastChar(TEXT('_'), Underscore) && Underscore > 0)
			{
				const FString Tail = Base.RightChop(Underscore + 1);
				if (Tail.Len() > 0 && Tail.IsNumeric())
				{
					Base.LeftInline(Underscore);
				}
			}
			if (!SeenBase.Contains(Base))
			{
				SeenBase.Add(Base);
				continue;
			}
			// 두 번째부터는 겹친 것이다. 다만 안에 이름 붙은 위젯이 있으면 두고 본다.
			bool bHasNamed = false;
			TArray<UWidget*> Inside;
			Tree->GetChildWidgets(Child, Inside);
			for (const UWidget* Each : Inside)
			{
				if (Each && Each->bIsVariable)
				{
					bHasNamed = true;
					break;
				}
			}
			if (bHasNamed)
			{
				continue;
			}
			Discard(Tree, Child);
			++Removed;
		}
		return Removed;
	}

	/**
	 * 빠진 위젯을 채운다.
	 *
	 * @param bSpecLaidOut  배치를 명세(`Config/UI/*.layout`)대로 짠 뒤인가. 참이면 **자동 틀을 안 만든다** —
	 *                      명세가 트리를 새로 짜서 자동 틀이 없는 상태인데, 그걸 보고 틀을 또 만들면
	 *                      명세가 놓은 판 위에 `AutoSize` · `AutoLayout`이 겹쳐 앉는다.
	 */
	int32 Scaffold(UWidgetBlueprint* Blueprint, bool bQuiet, bool bSpecLaidOut)
	{
		UClass* Parent = Blueprint->ParentClass;
		UWidgetTree* Tree = Blueprint->WidgetTree;
		const FScopedTransaction Transaction(LOCTEXT("Scaffold", "Widget Builder: Scaffold"));
		Blueprint->Modify();
		Tree->Modify();

		// 루트 종류는 배치가 정한다(`PickRootClass`). 캔버스는 자기 크기를 모르므로 아무 데나 쓰면 안 된다.
		if (!Tree->RootWidget)
		{
			UWidget* Root = Tree->ConstructWidget<UWidget>(PickRootClass(Parent), TEXT("Root"));
			Root->SetFlags(RF_Transactional);
			Root->bIsVariable = false;
			Tree->RootWidget = Root;
		}
		UPanelWidget* RootPanel = Cast<UPanelWidget>(Tree->RootWidget);
		if (!RootPanel)
		{
			Warn(TEXT("루트가 패널이 아니라 자동 배치를 붙일 수 없다."));
			return 0;
		}
		// **겹쳐 쌓인 틀을 먼저 치운다.** 예전 빌더는 돌 때마다 틀을 새로 만들어 붙였다(`AutoLayout_0` · `_1` · `_2`).
		// 이름이 번호로 끝나는 틀 조각이 루트에 여러 개 있으면, 첫 번째만 남기고 버린다.
		const int32 Removed = RemoveDuplicateFrames(Tree, RootPanel);

		FAutoFrame Frame = FindFrame(Tree);
		if (!Frame.Body && !bSpecLaidOut)
		{
			Frame = BuildFrame(Blueprint, RootPanel, Parent);
		}
		else if (Frame.Body && bSpecLaidOut && Frame.Body->GetChildrenCount() == 0)
		{
			// **명세로 짠 창에 빈 자동 틀이 얹혀 있으면 걷어 낸다.** `WB.AutoUpdateAll`이 명세 여부를 안 넘겨서 명세 창(관리자 · 모드)
			// 위에 흐린 판 · 제목 · 빈 스크롤이 한 겹 더 떠 창이 두 겹으로 보였다. 틀의 맨 위 조각(루트의 자식)을 통째로 버린다.
			UWidget* Top = Frame.Body;
			while (Top && Top->GetParent() && Top->GetParent() != RootPanel)
			{
				Top = Top->GetParent();
			}
			if (Top && Top->GetParent() == RootPanel && Top->GetName().StartsWith(TEXT("Auto")))
			{
				Say(FString::Printf(TEXT("%s: 명세 창에 얹힌 빈 자동 틀(%s)을 걷어 낸다"), *Blueprint->GetName(), *Top->GetName()));
				Discard(Tree, Top);
			}
			Frame = FAutoFrame();
		}

		const TArray<FObjectProperty*> Binds = BindProperties(Parent);
		int32 Added = 0;
		TArray<FString> Skipped;

		// 1. 만들기(붙이기는 다음 단계 — `WBParent`가 가리키는 위젯이 아직 없을 수 있다).
		//    **만든 위젯을 손에 들고 간다.** 아직 트리에 안 붙은 위젯은 `FindWidget`으로 찾을 수 없다(루트에서 훑기 때문).
		TArray<TPair<FObjectProperty*, UWidget*>> Created;
		for (FObjectProperty* Prop : Binds)
		{
			if (UWidget* Existing = Tree->FindWidget(Prop->GetFName()))
			{
				Existing->bIsVariable = true;
				continue;
			}
			if (bSpecLaidOut)
			{
				// **명세에 안 적힌 것은 안 쓰겠다는 뜻이다.** 자동으로 끼우면 명세가 정한 자리가 흐트러진다.
				continue;
			}
			UClass* Concrete = PickConcreteClass(Prop->PropertyClass, Prop->GetName(), Meta(Prop, TEXT("WBClass")));
			if (!Concrete)
			{
				Skipped.Add(FString::Printf(TEXT("%s(%s 부모의 위젯 블루프린트가 먼저 있어야 한다)"), *Prop->GetName(), *Prop->PropertyClass->GetName()));
				continue;
			}
			if (UWidget* Made = ConstructNamed(Blueprint, Concrete, Prop->GetName()))
			{
				// `WBStyle` · `WBFont` · `WBFillType` · `WBRounded` — C++이 정한 역할이 이름 추측보다 우선한다.
				ApplyStyleHints(Made, Prop);
				Created.Emplace(Prop, Made);
			}
		}

		// 2. 붙이기.
		for (const TPair<FObjectProperty*, UWidget*>& Pair : Created)
		{
			if (PlaceBound(Blueprint, Frame, RootPanel, Pair.Key, Pair.Value, Created))
			{
				++Added;
			}
			else if (Pair.Value && !Pair.Value->GetParent())
			{
				Discard(Tree, Pair.Value);
			}
		}

		// 3. `WBFill`: 다른 부모로 만든 위젯 블루프린트를 묶음 안에 넣는다(HUD 조각처럼).
		int32 Filled = FillPanel(Blueprint, RootPanel, Meta(Parent, TEXT("WBFill")));
		for (FObjectProperty* Prop : Binds)
		{
			const FString Fill = Meta(Prop, TEXT("WBFill"));
			if (!Fill.IsEmpty())
			{
				Filled += FillPanel(Blueprint, Cast<UPanelWidget>(Tree->FindWidget(Prop->GetFName())), Fill);
			}
		}

		const int32 FontFixed = ApplyUiFont(Blueprint);
		if (Added > 0 || Filled > 0 || FontFixed > 0)
		{
			Touch(Blueprint, true);
		}
		if (Removed > 0)
		{
			Say(FString::Printf(TEXT("%s: 겹쳐 쌓여 있던 틀 %d개를 치웠다."), *Blueprint->GetName(), Removed));
			Touch(Blueprint, true);
		}
		if (!bQuiet || Skipped.Num() > 0)
		{
			Say(FString::Printf(TEXT("%s: 위젯 %d개 추가%s%s"), *Blueprint->GetName(), Added,
			                    Filled > 0 ? *FString::Printf(TEXT(" · 조각 %d개"), Filled) : TEXT(""),
			                    Skipped.Num() > 0 ? *(TEXT(" · 건너뜀: ") + FString::Join(Skipped, TEXT(", "))) : TEXT("")));
		}
		return Added + Filled;
	}

	void PrintTree(const UWidget* Widget, int32 Depth, const TSet<FName>& BindNames)
	{
		if (!Widget)
		{
			return;
		}
		Say(FString::Printf(TEXT("%s%s (%s)%s%s"), *FString::ChrN(Depth * 2, TEXT(' ')), *Widget->GetName(), *Widget->GetClass()->GetName(),
		                    BindNames.Contains(Widget->GetFName()) ? TEXT("  ★연결") : TEXT(""), Widget->bIsVariable ? TEXT("") : TEXT("  (변수 아님)")));
		if (const UPanelWidget* Panel = Cast<UPanelWidget>(Widget))
		{
			for (int32 Index = 0; Index < Panel->GetChildrenCount(); ++Index)
			{
				PrintTree(Panel->GetChildAt(Index), Depth + 1, BindNames);
			}
		}
	}

	void Info(UWidgetBlueprint* Blueprint)
	{
		UClass* Parent = Blueprint->ParentClass;
		Say(FString::Printf(TEXT("==== %s  (부모 %s)  %s"), *Blueprint->GetName(), *GetNameSafe(Parent), *Blueprint->GetPathName()));

		TSet<FName> BindNames;
		const TArray<FObjectProperty*> Binds = BindProperties(Parent);
		for (const FObjectProperty* Prop : Binds)
		{
			BindNames.Add(Prop->GetFName());
		}
		Say(TEXT("-- 트리"));
		PrintTree(Blueprint->WidgetTree->RootWidget, 1, BindNames);

		Say(TEXT("-- 부모가 받는 위젯 이름"));
		for (const FObjectProperty* Prop : Binds)
		{
			const UWidget* Widget = Blueprint->WidgetTree->FindWidget(Prop->GetFName());
			const bool bTypeOk = Widget && Widget->IsA(Prop->PropertyClass);
			Say(FString::Printf(TEXT("  %s %-26s %-18s%s"), Widget ? (bTypeOk ? TEXT("✔") : TEXT("✖종류")) : TEXT("·"), *Prop->GetName(),
			                    *Prop->PropertyClass->GetName(), Prop->HasMetaData(TEXT("BindWidget")) ? TEXT("  필수") : TEXT("")));
		}

		const UObject* Defaults = Blueprint->GeneratedClass ? Blueprint->GeneratedClass->GetDefaultObject() : nullptr;
		Say(TEXT("-- 줄 · 조각 클래스 (WB.Default 이름 값)"));
		for (TFieldIterator<FClassProperty> It(Parent); It; ++It)
		{
			if (!It->HasAnyPropertyFlags(CPF_Edit))
			{
				continue;
			}
			const UObject* Value = Defaults ? It->GetObjectPropertyValue_InContainer(Defaults) : nullptr;
			Say(FString::Printf(TEXT("  %-26s = %-24s (부모 %s)"), *It->GetName(), *GetNameSafe(Value), *It->MetaClass->GetName()));
		}

		Say(TEXT("-- BP 이벤트 (구현하면 C++이 부른다)"));
		for (TFieldIterator<UFunction> It(Parent); It; ++It)
		{
			if (It->HasAnyFunctionFlags(FUNC_BlueprintEvent) && !It->HasAnyFunctionFlags(FUNC_Native) && It->GetOuterUClass()->IsChildOf(UUserWidget::StaticClass())
				&& It->GetOuterUClass() != UUserWidget::StaticClass())
			{
				Say(FString::Printf(TEXT("  %s"), *It->GetName()));
			}
		}
		Say(TEXT("-- 부를 수 있는 함수 (WB.Bind 위젯 이벤트 함수)"));
		for (TFieldIterator<UFunction> It(Parent); It; ++It)
		{
			if (It->HasAnyFunctionFlags(FUNC_BlueprintCallable) && !It->HasAnyFunctionFlags(FUNC_BlueprintPure) && It->GetOuterUClass()->IsChildOf(UUserWidget::StaticClass())
				&& It->GetOuterUClass() != UUserWidget::StaticClass())
			{
				Say(FString::Printf(TEXT("  %s"), *It->GetName()));
			}
		}
	}

	bool BindEvent(UWidgetBlueprint* Blueprint, const FString& WidgetName, const FString& EventName, const FString& FunctionName)
	{
		UWidget* Widget = Blueprint->WidgetTree->FindWidget(FName(*WidgetName));
		if (!Widget)
		{
			Warn(FString::Printf(TEXT("위젯 '%s'가 없다."), *WidgetName));
			return false;
		}
		FMulticastDelegateProperty* Delegate = FindFProperty<FMulticastDelegateProperty>(Widget->GetClass(), FName(*EventName));
		if (!Delegate)
		{
			TArray<FString> Names;
			for (TFieldIterator<FMulticastDelegateProperty> It(Widget->GetClass()); It; ++It)
			{
				if (It->HasAnyPropertyFlags(CPF_BlueprintAssignable))
				{
					Names.Add(It->GetName());
				}
			}
			Warn(FString::Printf(TEXT("%s에 이벤트 '%s'가 없다. 있는 것: %s"), *Widget->GetClass()->GetName(), *EventName, *FString::Join(Names, TEXT(", "))));
			return false;
		}
		// 이벤트 노드는 위젯 변수를 가리킨다. 변수가 아니면 켜고 스켈레톤을 다시 짠다.
		if (!Widget->bIsVariable)
		{
			Widget->bIsVariable = true;
			FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
		}
		FObjectProperty* WidgetProp = Blueprint->SkeletonGeneratedClass ? FindFProperty<FObjectProperty>(Blueprint->SkeletonGeneratedClass, Widget->GetFName()) : nullptr;
		if (!WidgetProp)
		{
			FKismetEditorUtilities::CompileBlueprint(Blueprint);
			WidgetProp = Blueprint->SkeletonGeneratedClass ? FindFProperty<FObjectProperty>(Blueprint->SkeletonGeneratedClass, Widget->GetFName()) : nullptr;
		}
		UFunction* Function = Blueprint->SkeletonGeneratedClass ? Blueprint->SkeletonGeneratedClass->FindFunctionByName(FName(*FunctionName)) : nullptr;
		if (!WidgetProp || !Function)
		{
			Warn(FString::Printf(TEXT("%s — `WB.Info`로 부를 수 있는 함수를 볼 것."), !WidgetProp ? TEXT("위젯 변수를 못 찾았다") : *FString::Printf(TEXT("함수 '%s'가 없다"), *FunctionName)));
			return false;
		}

		const FScopedTransaction Transaction(LOCTEXT("Bind", "Widget Builder: Bind Event"));
		Blueprint->Modify();
		UEdGraph* Graph = FBlueprintEditorUtils::FindEventGraph(Blueprint);
		if (!Graph)
		{
			Warn(TEXT("이벤트 그래프가 없다."));
			return false;
		}
		Graph->Modify();

		UK2Node_ComponentBoundEvent* EventNode = const_cast<UK2Node_ComponentBoundEvent*>(
			FKismetEditorUtilities::FindBoundEventForComponent(Blueprint, Delegate->GetFName(), WidgetProp->GetFName()));
		if (!EventNode)
		{
			EventNode = FEdGraphSchemaAction_K2NewNode::SpawnNode<UK2Node_ComponentBoundEvent>(Graph, Graph->GetGoodPlaceForNewNode(), EK2NewNodeFlags::None,
				[WidgetProp, Delegate](UK2Node_ComponentBoundEvent* NewNode)
				{
					NewNode->InitializeComponentBoundEventParams(WidgetProp, Delegate);
				});
		}
		if (!EventNode)
		{
			Warn(TEXT("이벤트 노드를 만들지 못했다."));
			return false;
		}

		// 이미 이어진 노드가 있으면 그 줄 끝에 붙인다.
		const UEdGraphSchema_K2* Schema = GetDefault<UEdGraphSchema_K2>();
		UEdGraphNode* LastNode = EventNode;
		UEdGraphPin* Out = EventNode->FindPin(UEdGraphSchema_K2::PN_Then);
		for (int32 Guard = 0; Out && Out->LinkedTo.Num() > 0 && Guard < 64; ++Guard)
		{
			LastNode = Out->LinkedTo[0]->GetOwningNode();
			Out = LastNode->FindPin(UEdGraphSchema_K2::PN_Then);
		}
		UK2Node_CallFunction* Call = FEdGraphSchemaAction_K2NewNode::SpawnNode<UK2Node_CallFunction>(Graph,
			FVector2D(LastNode->NodePosX + 380.f, LastNode->NodePosY), EK2NewNodeFlags::None,
			[Function](UK2Node_CallFunction* NewNode)
			{
				NewNode->SetFromFunction(Function);
			});
		if (!Call)
		{
			Warn(TEXT("함수 노드를 만들지 못했다."));
			return false;
		}
		if (Out && Call->GetExecPin())
		{
			Schema->TryCreateConnection(Out, Call->GetExecPin());
		}
		// 이벤트가 넘기는 값(글자 · 값)을 이름이 같은 인자에 잇는다.
		for (UEdGraphPin* Pin : EventNode->Pins)
		{
			if (Pin->Direction == EGPD_Output && Pin->PinType.PinCategory != UEdGraphSchema_K2::PC_Exec && Pin->PinType.PinCategory != UEdGraphSchema_K2::PC_Delegate)
			{
				if (UEdGraphPin* In = Call->FindPin(Pin->PinName, EGPD_Input))
				{
					Schema->TryCreateConnection(Pin, In);
				}
			}
		}
		FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
		Say(FString::Printf(TEXT("연결: %s.%s → %s"), *WidgetName, *EventName, *FunctionName));
		return true;
	}
}

#undef LOCTEXT_NAMESPACE
