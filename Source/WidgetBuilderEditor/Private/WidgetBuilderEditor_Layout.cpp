#include "WidgetBuilderEditorPrivate.h"

#define LOCTEXT_NAMESPACE "WidgetBuilder"

namespace WB
{

	/** 한 줄을 뜯는다. `이름 @Anchor pos(0,12) style=Card fill` — 규칙(따옴표 안 빈칸 등)은 `ForgeLayoutRules.cpp` */
	bool ParseLayoutLine(const FString& Raw, FWBLayoutLine& Out)
	{
		return ForgeLayout::ParseLine(Raw, Out);
	}

	/**
	 * **이름에 역할을 적어 둔다.** `L_Title_0` · `L_Header_1` · `L_Text_2`
	 *
	 * 게임이 도는 동안 얼굴을 입히는 쪽(`CBUITheme`)은 **위젯 이름으로** 글자의 역할을 짐작한다.
	 * 그런데 명세에 적은 `style=Title`은 **만들 때 한 번** 반영될 뿐이고, 실행 중에 이름을 보고
	 * 다시 칠하는 순간 덮어써진다 — 이름이 `L_Text_0`이면 제목이라고 적어 두었어도 본문이 된다.
	 * 설정 화면의 `설정`이 본문 크기로 나오던 것이 이것이다.
	 *
	 * 이름에 역할을 실어 두면 두 곳이 같은 말을 한다. 명세가 유일한 출처로 남는다.
	 */
	FString LiteralName(const FWBLayoutLine& Line)
	{
		return ForgeLayout::LiteralBaseName(Line);
	}

	/** 종류 이름 → 위젯 클래스. 짧은 이름(`HBox` · `VBox`)도 받는다. */
	UClass* LayoutClassFor(const FString& Token)
	{
		const FString Key = Token.ToLower();
		if (Key == TEXT("hbox") || Key == TEXT("row"))
		{
			return UHorizontalBox::StaticClass();
		}
		if (Key == TEXT("vbox") || Key == TEXT("column") || Key == TEXT("stack"))
		{
			return UVerticalBox::StaticClass();
		}
		if (Key == TEXT("canvas"))
		{
			return UCanvasPanel::StaticClass();
		}
		if (Key == TEXT("text") || Key == TEXT("label"))
		{
			return UTextBlock::StaticClass();
		}
		if (Key == TEXT("bar"))
		{
			return UProgressBar::StaticClass();
		}
		if (Key == TEXT("spacer") || Key == TEXT("gapfill"))
		{
			return USpacer::StaticClass();
		}
		return ResolveClass(Token, UWidget::StaticClass());
	}

	/** 레이아웃 파일 경로(없으면 빈 문자열). */
	FString FindLayoutFile(const UClass* Parent)
	{
		if (!Parent)
		{
			return FString();
		}
		const FString Path = FPaths::ProjectConfigDir() / TEXT("UI") / (Parent->GetName() + TEXT(".layout"));
		return FPaths::FileExists(Path) ? Path : FString();
	}

	/**
	 * 한 위젯에 명세대로 칸 값을 넣는다.
	 *
	 * @param bOuter  부모 칸에 직접 앉은 위젯인가. `size()`를 준 줄은 크기 상자로 한 겹 감싸므로,
	 *                안쪽 위젯은 크기 상자의 칸에 앉아 있다 — 거기에 앵커 경고를 띄우면 헛말이 된다.
	 */
	void ApplyLayoutOptions(UWidget* Widget, const FWBLayoutLine& Line, bool bOuter)
	{
		if (!Widget)
		{
			return;
		}
		// 칸 값(캔버스 배치 · 상자 여백 · 채움 · 정렬 · 겹침 · margin) — 떠 있는 미리보기(ForgeUILive)와 같은 함수.
		// 상자 안에서 조용히 무시되는 `@앵커`는 경고로(말해 주지 않으면 화면에 띄워 보기 전까지 모른다)
		TArray<FString> SlotProblems;
		ForgeLayout::ApplySlotRules(Widget, Line, bOuter, SlotProblems);
		for (const FString& Problem : SlotProblems)
		{
			Warn(Problem);
		}

		// 글자 · 모양
		if (const FString* Style = Line.Options.Find(TEXT("style")))
		{
			ApplyStyle(Widget, *Style);
		}
		if (const FString* Literal = Line.Options.Find(TEXT("text")))
		{
			if (UTextBlock* Text = Cast<UTextBlock>(Widget))
			{
				Text->SetText(LocalizableText(Text, *Literal));
			}
			else if (UButton* Button = Cast<UButton>(Widget))
			{
				SetButtonLabel(Button, *Literal);
			}
		}
		if (Line.Flags.Contains(TEXT("hidden")))
		{
			Widget->SetVisibility(ESlateVisibility::Collapsed);
		}
		else if (Widget->GetVisibility() == ESlateVisibility::Collapsed)
		{
			// **`hidden`을 지우면 다시 보인다** — 예전엔 접기만 해서, 명세에서 `hidden`을 뗀 단추가 에셋에 접힌 채 남았다(메인 메뉴 `병사 · 무기` 탭, 2026-10-28)
			Widget->SetVisibility(ESlateVisibility::Visible);
		}
		// 글자는 기본으로 줄을 안 바꾼다 — 설명 한 문단을 넣으면 한 줄로 뻗어 판 밖으로 나간다.
		//
		// **배치에 적힌 대로 켜고 끈다.** 예전에는 켜기만 해서, 규격에서 `wrap`을 지워도 에셋에 남아
		// 있었다 — 병사 설정의 한 줄 요약이 규격을 고친 뒤에도 `특전 1` / `개`로 계속 끊겼다.
		// 줄바꿈을 켜는 길은 여기 하나뿐이라(C++은 안 켠다) 배치가 정답이다.
		if (UTextBlock* Wrapped = Cast<UTextBlock>(Widget))
		{
			Wrapped->SetAutoWrapText(Line.Flags.Contains(TEXT("wrap")));
		}
		if (const FString* PadValue = Line.Options.Find(TEXT("pad")))
		{
			// 테두리는 자기 안쪽 여백을 스스로 가진다.
			if (UBorder* Border = Cast<UBorder>(Widget))
			{
				const TArray<float> Numbers2 = Numbers(*PadValue);
				Border->SetPadding(Numbers2.Num() == 4 ? FMargin(Numbers2[0], Numbers2[1], Numbers2[2], Numbers2[3])
				                                       : (Numbers2.Num() == 2 ? FMargin(Numbers2[0], Numbers2[1])
				                                                              : FMargin(Numbers2.Num() == 1 ? Numbers2[0] : 0.f)));
			}
		}
	}

	/**
	 * `width(n)` · `height(n)`는 크기 상자로 감싼다(칸이 크기를 안 정해 주는 자리에서도 먹게).
	 * `minwidth(n)` · `minheight(n)`는 **최소만** 준다 — 글자 크기 · 긴 번역으로 내용이 커지면 칸도 커진다. 설정 창 줄이 44 고정이라
	 * 고르는 칸(콤보 — 본문 줄 높이 + 안쪽 여백 52)이 눌려 값 글자가 판 밖으로 삐져나왔다.
	 */
	UWidget* WrapLayoutSize(UWidgetTree* Tree, UWidget* Widget, const FWBLayoutLine& Line)
	{
		const FString* Width = Line.Options.Find(TEXT("width"));
		const FString* Height = Line.Options.Find(TEXT("height"));
		const FString* MinWidth = Line.Options.Find(TEXT("minwidth"));
		const FString* MinHeight = Line.Options.Find(TEXT("minheight"));
		if (!Width && !Height && !MinWidth && !MinHeight)
		{
			return Widget;
		}
		USizeBox* Box = NewFramePart<USizeBox>(Tree, *(Widget->GetName() + TEXT("_Size")));
		if (Width)
		{
			Box->SetWidthOverride(FCString::Atof(**Width));
		}
		if (Height)
		{
			Box->SetHeightOverride(FCString::Atof(**Height));
		}
		if (MinWidth)
		{
			Box->SetMinDesiredWidth(FCString::Atof(**MinWidth));
		}
		if (MinHeight)
		{
			Box->SetMinDesiredHeight(FCString::Atof(**MinHeight));
		}
		Box->AddChild(Widget);
		return Box;
	}

	/**
	 * **명세대로 트리를 짠다.** 이미 있는 이름(부모 C++이 받는 위젯)은 새로 만들지 않고 자리만 옮긴다 —
	 * 디자이너가 그 위젯에 손댄 값이 살아남는다.
	 * @return 놓은 위젯 수. 파일이 없거나 비면 -1
	 */
	int32 ApplyLayoutFile(UWidgetBlueprint* Blueprint, const FString& FilePath, TArray<FString>& OutProblems)
	{
		FString Text;
		if (!FFileHelper::LoadFileToString(Text, *FilePath))
		{
			return -1;
		}
		UWidgetTree* Tree = Blueprint->WidgetTree;
		UClass* Parent = Blueprint->ParentClass;
		if (!Tree || !Parent)
		{
			return -1;
		}

		TArray<FString> Lines;
		Text.ParseIntoArrayLines(Lines, false);

		/**
		 * **트리에 속한 것 전부에서 찾는다.**
		 *
		 * `FindWidget`은 루트에서 훑는다. 그런데 묶음을 먼저 떼어 내면 그 안에 있던 위젯은 루트에서
		 * 안 보인다 — 못 찾으니 없는 줄 알고 새로 만들고, 옛것은 묶음 안에 그대로 남는다.
		 * **돌릴 때마다 한 벌씩 쌓인다**(조준선 팔이 세 벌이었다).
		 */
		/**
		 * **두 군데서 훑는다.**
		 *
		 * 루트에서 닿는 것(`GetAllWidgets`)과 트리에 딸린 것(`ForEachObjectWithOuter`)은 서로 빠지는
		 * 것이 있다 — 떼어만 놓은 것은 앞쪽에서 안 보이고, 다른 데 소속된 것은 뒤쪽에서 안 보인다.
		 * 하나만 쓰면 못 찾은 쪽이 남아서 **돌릴 때마다 한 벌씩 쌓인다**(조준선 팔이 세 벌이었다).
		 */
		/**
		 * **부모-자식 링크를 직접 탄다.**
		 *
		 * `GetAllWidgets`도 `ForEachObjectWithOuter`도 트리에 소속된 것만 안다. 그런데 예전 빌더가
		 * 만든 조각 중에는 **트리가 아닌 데 소속된 것**이 섞여 있어서 둘 다 놓친다 — 놓치면 떼어
		 * 내지도 못하고, 부모 안에 남아 있으니 버려지지도 않는다. 이름이 같은 위젯이 한 상자에 셋씩
		 * 들어 있던 것이 그것이다(무기 칸에 `거치 · 전방위`가 세 번 떴다).
		 *
		 * 실제로 화면에 나오는 것은 부모가 쥐고 있는 것뿐이므로, 그 링크를 타면 하나도 안 빠진다.
		 */
		TFunction<void(UWidget*, TArray<UWidget*>&)> Gather = [&Gather](UWidget* Widget, TArray<UWidget*>& Out)
		{
			if (!Widget || Out.Contains(Widget))
			{
				return;
			}
			Out.Add(Widget);
			if (UPanelWidget* Panel = Cast<UPanelWidget>(Widget))
			{
				const int32 Count = Panel->GetChildrenCount();
				for (int32 Index = 0; Index < Count; ++Index)
				{
					Gather(Panel->GetChildAt(Index), Out);
				}
			}
		};

		TArray<UWidget*> Everything;
		Gather(Tree->RootWidget, Everything);
		ForEachObjectWithOuter(Tree, [&Everything](UObject* Object)
		{
			if (UWidget* Widget = Cast<UWidget>(Object))
			{
				Everything.AddUnique(Widget);
			}
		}, true);

		TMap<FName, UWidget*> InTree;
		for (UWidget* Widget : Everything)
		{
			// 같은 이름이 여럿이면 **처음 것만** 쓴다. 나머지는 아래에서 어디에도 안 붙어 버려진다.
			InTree.FindOrAdd(Widget->GetFName(), Widget);
		}

		/**
		 * **전부 떼어 놓고 시작한다.**
		 *
		 * 묶음만 떼면 그 안의 옛 위젯이 묶음에 딸린 채로 다시 들어온다. 명세는 같은 이름을 하나만
		 * 아니까 나머지는 손도 못 대고, 돌릴 때마다 한 벌씩 쌓인다 — 조준선 팔이 세 벌이었다.
		 */
		for (UWidget* Widget : Everything)
		{
			Widget->Modify();
			Widget->RemoveFromParent();
		}

		// 이름 붙은 위젯을 미리 떼어 둔다(자리를 옮기는 것이지 다시 만드는 것이 아니다).
		TMap<FName, UWidget*> Named;
		TMap<FName, FObjectProperty*> Props;
		for (FObjectProperty* Prop : BindProperties(Parent))
		{
			Props.Add(Prop->GetFName(), Prop);
			if (UWidget** Widget = InTree.Find(Prop->GetFName()))
			{
				(*Widget)->Modify();
				(*Widget)->RemoveFromParent();
				Named.Add(Prop->GetFName(), *Widget);
			}
		}
		// 위에서 전부 떼어 놓았으므로 옛 루트를 따로 비울 것이 없다.

		TArray<UPanelWidget*> Stack;
		int32 Placed = 0;
		for (const FString& Raw : Lines)
		{
			FWBLayoutLine Line;
			if (!ParseLayoutLine(Raw, Line))
			{
				continue;
			}

			// 이름이 부모가 받는 것이면 그 위젯, 아니면 종류로 새로 만든다.
			UWidget* Widget = nullptr;
			const FName AsName(*Line.Token);
			if (UWidget** Existing = Named.Find(AsName))
			{
				Widget = *Existing;

				/**
				 * **종류가 바뀌었으면 갈아 끼운다.**
				 *
				 * C++에서 `NoWeaponGroup`을 글자로, `EmptyIndicator`를 글자로 바꿔도 이미 만들어 둔
				 * 위젯 블루프린트에는 예전 종류가 남는다. 그 예전 종류는 대개 빈 `Image`라서 화면에는
				 * **정체불명의 검은 막대와 흰 네모**로 그려진다 — 화면만 봐서는 무엇이 잘못됐는지 모른다.
				 */
				if (FObjectProperty* const* Prop = Props.Find(AsName))
				{
					UClass* Wanted = PickConcreteClass((*Prop)->PropertyClass, Line.Token, Meta(*Prop, TEXT("WBClass")));
					if (Wanted && !Widget->IsA(Wanted))
					{
						Say(FString::Printf(TEXT("%s: '%s' 종류가 %s → %s로 바뀌어 다시 만든다"), *Blueprint->GetName(),
						                    *Line.Token, *Widget->GetClass()->GetName(), *Wanted->GetName()));
						Discard(Tree, Widget);
						Widget = Tree->ConstructWidget<UWidget>(Wanted, AsName);
						if (Widget)
						{
							Widget->SetFlags(RF_Transactional);
							Widget->bIsVariable = true;
							Decorate(Tree, Widget, Line.Token);
							ApplyStyleHints(Widget, *Prop);
						}
						Named.Add(AsName, Widget);
					}
				}
			}
			else if (FObjectProperty* const* NewBind = Props.Find(AsName))
			{
				/**
				 * **C++이 받기로 한 이름인데 에셋에 아직 없다.**
				 *
				 * 이름만으로는 종류를 알 수 없다 — `CompassStrip`이라는 클래스는 세상에 없다. 그래서
				 * 여기서 안 만들어 주면 **명세에 적어 둔 것이 영영 안 생긴다.** 나침반의 눈금과 방위
				 * 글자가 통째로 빠져 있던 것이 이것이고, 화면만 봐서는 그냥 "디자인이 이상하다"로 보인다.
				 *
				 * 종류는 속성이 알고 있다(`WBClass` 힌트가 있으면 그것이 먼저다).
				 */
				if (UClass* Wanted = PickConcreteClass((*NewBind)->PropertyClass, Line.Token, Meta(*NewBind, TEXT("WBClass"))))
				{
					Widget = Tree->ConstructWidget<UWidget>(Wanted, AsName);
					if (Widget)
					{
						Widget->SetFlags(RF_Transactional);
						Widget->bIsVariable = true;
						Decorate(Tree, Widget, Line.Token);
						ApplyStyleHints(Widget, *NewBind);
						Say(FString::Printf(TEXT("%s: '%s'가 없어 %s로 새로 만든다"), *Blueprint->GetName(),
						                    *Line.Token, *Wanted->GetName()));
					}
				}
			}
			else if (UClass* Class = LayoutClassFor(Line.Token))
			{
				Widget = Class->IsChildOf(UUserWidget::StaticClass())
					? Tree->ConstructWidget<UUserWidget>(Class, MakeUniqueObjectName(Tree, Class, FName(*LiteralName(Line))))
					: Tree->ConstructWidget<UWidget>(Class, MakeUniqueObjectName(Tree, Class, FName(*LiteralName(Line))));
				if (Widget)
				{
					Widget->SetFlags(RF_Transactional);
					Widget->bIsVariable = false;
				}
			}
			if (!Widget)
			{
				OutProblems.Add(FString::Printf(TEXT("%s: `%s`를 만들 수 없다(이름도 종류도 아니다)"), *Blueprint->GetName(), *Line.Token));
				continue;
			}

			// 깊이에 맞게 부모를 고른다.
			Stack.SetNum(FMath::Min(Stack.Num(), Line.Indent), EAllowShrinking::No);
			if (Stack.Num() == 0)
			{
				// 첫 줄이 루트다.
				UPanelWidget* AsPanel = Cast<UPanelWidget>(Widget);
				if (!AsPanel)
				{
					OutProblems.Add(FString::Printf(TEXT("%s: 첫 줄(`%s`)은 담을 수 있는 것이어야 한다"), *Blueprint->GetName(), *Line.Token));
					continue;
				}
				Tree->RootWidget = AsPanel;
				Stack.Add(AsPanel);
				++Placed;
				continue;
			}

			UPanelWidget* Into = Stack.Last();
			/**
			 * **배치가 버튼 안에 무엇을 넣으면 자동 이름표를 뺀다.**
			 *
			 * 버튼은 아이를 하나만 담는데 `Decorate`가 이미 이름표(`…_Label`)를 넣어 두었다. 그대로 두면
			 * 배치에 적은 아이가 "이미 차 있음"으로 **조용히 빠지고** 이름표만 남는다 — 부위 고르기의
			 * 그림 단추가 그림 대신 `BROWSE`라는 글자로 떴다.
			 */
			if (Into->IsA<UButton>())
			{
				for (int32 Child = Into->GetChildrenCount() - 1; Child >= 0; --Child)
				{
					UWidget* Existing = Into->GetChildAt(Child);
					if (Existing && Existing != Widget && Existing->GetName().Contains(TEXT("_Label")))
					{
						Discard(Tree, Existing);
					}
				}
			}
			UWidget* ToAttach = WrapLayoutSize(Tree, Widget, Line);
			// 스크롤이 필요하면 한 겹 더.
			if (Line.Flags.Contains(TEXT("scroll")) || Line.Flags.Contains(TEXT("hscroll")))
			{
				UScrollBox* Scroll = NewFramePart<UScrollBox>(Tree, *(Widget->GetName() + TEXT("_Scroll")));
				Scroll->SetOrientation(Line.Flags.Contains(TEXT("hscroll")) ? Orient_Horizontal : Orient_Vertical);
				Scroll->AddChild(ToAttach);
				ToAttach = Scroll;
			}
			if (!Attach(Into, ToAttach, INDEX_NONE))
			{
				OutProblems.Add(FString::Printf(TEXT("%s: `%s`를 `%s` 안에 넣지 못했다"), *Blueprint->GetName(), *Line.Token, *Into->GetName()));
				continue;
			}
			// 크기 상자로 감쌌으면 칸 값은 상자에, 모양은 안쪽 위젯에.
			ApplyLayoutOptions(ToAttach, Line);
			if (ToAttach != Widget)
			{
				ApplyLayoutOptions(Widget, Line, false);
			}
			++Placed;

			if (UPanelWidget* AsPanel = Cast<UPanelWidget>(Widget))
			{
				Stack.Add(AsPanel);
			}
		}

		// 명세에 안 적힌 이름 붙은 위젯은 잃지 않게 루트에 다시 담는다.
		for (const TPair<FName, UWidget*>& Pair : Named)
		{
			if (Pair.Value && !Pair.Value->GetParent() && Tree->RootWidget != Pair.Value)
			{
				if (UPanelWidget* Root = Cast<UPanelWidget>(Tree->RootWidget))
				{
					Attach(Root, Pair.Value, INDEX_NONE);
					OutProblems.Add(FString::Printf(TEXT("%s: `%s`가 명세에 없다 — 루트에 그냥 담았다"), *Blueprint->GetName(), *Pair.Key.ToString()));
				}
			}
		}

		/**
		 * **어디에도 안 붙은 것은 버린다.**
		 *
		 * 명세대로 다 짜고 나면, 예전 틀 조각이나 떼어만 놓고 안 쓴 것이 트리에 남아 있을 수 있다.
		 * 그냥 두면 다음 판에서 같은 이름으로 또 걸려 이름이 겹치고, 화면에는 정체불명의 판으로 뜬다.
		 */
		{
			// 닿는 것도 같은 방법으로 센다 — 트리 소속이 아닌 조각까지 세야 남은 것을 가릴 수 있다.
			TArray<UWidget*> Reachable;
			Gather(Tree->RootWidget, Reachable);
			const TSet<UWidget*> Kept(Reachable);
			TArray<UWidget*> Orphans;
			ForEachObjectWithOuter(Tree, [&Kept, &Orphans, Tree](UObject* Object)
			{
				UWidget* Widget = Cast<UWidget>(Object);
				if (Widget && Widget != Tree->RootWidget && !Kept.Contains(Widget))
				{
					Orphans.AddUnique(Widget);
				}
			}, true);
			for (UWidget* Orphan : Orphans)
			{
				Discard(Tree, Orphan);
			}
			if (Orphans.Num() > 0)
			{
				Say(FString::Printf(TEXT("%s: 안 쓰는 위젯 %d개 치웠다"), *Blueprint->GetName(), Orphans.Num()));
			}
		}

		ApplyUiFont(Blueprint);
		Touch(Blueprint, true);
		return Placed;
	}

	/** 레이아웃 파일이 있는 위젯을 전부 다시 짠다. */
	void LayoutAll(const FString& Prefix)
	{
		TMap<UClass*, UWidgetBlueprint*> Made;
		CollectGenerated(ResolvePrefix(Prefix), Made);
		if (Made.Num() == 0)
		{
			Warn(TEXT("만들어 둔 위젯 블루프린트가 없다 — 먼저 `WB.AutoAll`."));
			return;
		}
		TArray<FString> Problems;
		int32 Done = 0;
		for (const TPair<UClass*, UWidgetBlueprint*>& Pair : Made)
		{
			const FString File = FindLayoutFile(Pair.Key);
			if (File.IsEmpty())
			{
				continue;
			}
			if (ApplyLayoutFile(Pair.Value, File, Problems) >= 0)
			{
				++Done;
				Say(FString::Printf(TEXT("%s ← %s"), *Pair.Value->GetName(), *FPaths::GetCleanFilename(File)));
			}
		}
		if (Done == 0)
		{
			Warn(FString::Printf(TEXT("레이아웃 파일이 없다. %s 에 `<부모 클래스>.layout`을 두면 그대로 짠다."),
			                     *(FPaths::ProjectConfigDir() / TEXT("UI"))));
		}
		for (const FString& Problem : Problems)
		{
			Warn(TEXT("  ") + Problem);
		}
		LinkAndSave(Made, TEXT("레이아웃"));
	}

	/**
	 * **배치 규칙이 바뀌었을 때 다시 짠다.** 위젯을 지우지 않는다 — 이름 붙은 위젯과 디자이너가 넣은 위젯은 떼어 두었다가,
	 * 틀(`Auto…`)만 버리고 새 틀에 다시 넣는다. 그래서 명령 한 번이면 새 규칙이 기존 에셋에도 들어간다.
	 */
	int32 Relayout(UWidgetBlueprint* Blueprint, bool bQuiet)
	{
		UClass* Parent = Blueprint->ParentClass;
		UWidgetTree* Tree = Blueprint->WidgetTree;
		UPanelWidget* RootPanel = Cast<UPanelWidget>(Tree->RootWidget);
		if (!Parent || !RootPanel)
		{
			return 0;
		}

		// **루트 종류가 틀렸으면 루트부터 바꾼다.** 예전에 만든 위젯은 전부 캔버스 루트라, 목록 줄이 겹쳐 쌓인다.
		// 배치를 다시 짜면서 이것을 안 고치면 겹침은 영영 남는다.
		if (UClass* WantedRoot = PickRootClass(Parent); WantedRoot && RootPanel->GetClass() != WantedRoot)
		{
			Blueprint->Modify();
			Tree->Modify();
			// 아래 단계가 자식을 전부 떼어 내므로, 여기서는 빈 루트를 갈아 끼우기만 하면 된다.
			while (RootPanel->GetChildrenCount() > 0)
			{
				if (UWidget* Child = RootPanel->GetChildAt(0))
				{
					Child->RemoveFromParent();
					OrphanedByRootSwap.Add(Child);
				}
			}
			Discard(Tree, RootPanel);
			UWidget* NewRoot = Tree->ConstructWidget<UWidget>(WantedRoot, TEXT("Root"));
			NewRoot->SetFlags(RF_Transactional);
			NewRoot->bIsVariable = false;
			Tree->RootWidget = NewRoot;
			RootPanel = Cast<UPanelWidget>(NewRoot);
			if (!RootPanel)
			{
				return 0;
			}
		}
		const FScopedTransaction Transaction(LOCTEXT("Relayout", "Widget Builder: Relayout"));
		Blueprint->Modify();
		Tree->Modify();

		// 1. 이름 붙은 위젯(부모 C++이 받는 것)을 떼어 둔다.
		const TArray<FObjectProperty*> Binds = BindProperties(Parent);
		TArray<TPair<FObjectProperty*, UWidget*>> Saved;
		for (FObjectProperty* Prop : Binds)
		{
			UWidget* Widget = Tree->FindWidget(Prop->GetFName());
			if (!Widget)
			{
				// 루트를 갈아 끼우면서 트리 밖으로 나간 것도 찾는다.
				for (UWidget* Orphan : OrphanedByRootSwap)
				{
					if (Orphan && Orphan->GetFName() == Prop->GetFName())
					{
						Widget = Orphan;
						break;
					}
				}
			}
			if (Widget)
			{
				Widget->Modify();
				Widget->RemoveFromParent();
				Saved.Emplace(Prop, Widget);
			}
		}
		OrphanedByRootSwap.Reset();

		// 2. 디자이너가 손수 넣은 위젯(이름이 `Auto…`가 아닌 것)도 떼어 둔다. 그 아래는 통째로 따라온다.
		TArray<UWidget*> Extras;
		TFunction<void(UPanelWidget*)> Collect = [&Collect, &Extras](UPanelWidget* Panel)
		{
			TArray<UWidget*> Children;
			for (int32 Index = 0; Index < Panel->GetChildrenCount(); ++Index)
			{
				Children.Add(Panel->GetChildAt(Index));
			}
			for (UWidget* Child : Children)
			{
				if (!Child)
				{
					continue;
				}
				if (!Child->GetName().StartsWith(TEXT("Auto")))
				{
					Child->Modify();
					Child->RemoveFromParent();
					Extras.Add(Child);
					continue;
				}
				if (UPanelWidget* ChildPanel = Cast<UPanelWidget>(Child))
				{
					Collect(ChildPanel);
				}
			}
		};
		Collect(RootPanel);

		// 3. 남은 틀은 버린다.
		while (RootPanel->GetChildrenCount() > 0)
		{
			Discard(Tree, RootPanel->GetChildAt(0));
		}

		// 4. 새 틀에 다시 넣는다.
		FAutoFrame Frame = BuildFrame(Blueprint, RootPanel, Parent);
		int32 Placed = 0;
		for (const TPair<FObjectProperty*, UWidget*>& Pair : Saved)
		{
			if (PlaceBound(Blueprint, Frame, RootPanel, Pair.Key, Pair.Value, Saved))
			{
				++Placed;
			}
		}
		for (UWidget* Extra : Extras)
		{
			AddToBox(Frame.Body, Extra, false);
		}
		ApplyUiFont(Blueprint);
		Restyle(Blueprint);
		Touch(Blueprint, true);
		if (!bQuiet)
		{
			Say(FString::Printf(TEXT("%s: 배치를 다시 짰다 — 위젯 %d개%s"), *Blueprint->GetName(), Placed,
			                    Extras.Num() > 0 ? *FString::Printf(TEXT(" · 디자이너 위젯 %d개는 본문에 그대로"), Extras.Num()) : TEXT("")));
		}
		return Placed;
	}
}

#undef LOCTEXT_NAMESPACE
