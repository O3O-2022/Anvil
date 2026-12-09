#include "WidgetBuilderEditorPrivate.h"

#define LOCTEXT_NAMESPACE "WidgetBuilder"

namespace WB
{

	/** 접두어로 시작하는 C++ 부모로 만든 위젯 블루프린트를 모은다. */
	/**
	 * **에셋을 열지 않고** 우리 위젯 블루프린트를 추린다.
	 *
	 * 예전에는 부모가 무엇인지 보겠다고 프로젝트의 위젯 블루프린트를 **전부 불러왔다.** 마흔 개가 넘으면
	 * 창을 여는 데 스무 초가 걸린다 — 창이 뜨기도 전에 에디터가 멈춰 있던 것이 이것이다.
	 *
	 * 부모 클래스 이름은 에셋 레지스트리의 `ParentClass` 태그에 **이미 적혀 있다.** 그리고 그 부모가
	 * 네이티브면(`/Script/…`) 클래스는 모듈 안에 있어서 찾는 데도 로딩이 없다.
	 */
	void CollectGeneratedAssets(const FString& Prefix, TArray<TPair<UClass*, FAssetData>>& Out)
	{
		TArray<FAssetData> Assets;
		Registry().GetAssetsByClass(UWidgetBlueprint::StaticClass()->GetClassPathName(), Assets, true);
		for (const FAssetData& Asset : Assets)
		{
			FString Tag;
			if (!Asset.GetTagValue(FName(TEXT("ParentClass")), Tag))
			{
				continue;
			}
			UClass* Parent = FindObject<UClass>(nullptr, *FPackageName::ExportTextPathToObjectPath(Tag));
			// 네이티브 C++ 부모(접두어)만. 위젯 블루프린트를 부모로 한 것은 그 부모가 이미 처리된다.
			if (!Parent || !Parent->HasAnyClassFlags(CLASS_Native) || !Parent->GetName().StartsWith(Prefix))
			{
				continue;
			}
			if (BindProperties(Parent).Num() == 0)
			{
				continue;
			}
			Out.Add(TPair<UClass*, FAssetData>(Parent, Asset));
		}
		// 이름순으로 연다. 진행 창에 뜨는 순서가 목록 순서와 같아야 어디까지 왔는지 읽힌다.
		Out.Sort([](const TPair<UClass*, FAssetData>& A, const TPair<UClass*, FAssetData>& B)
		{
			return A.Value.AssetName.LexicalLess(B.Value.AssetName);
		});
	}

	void CollectGenerated(const FString& Prefix, TMap<UClass*, UWidgetBlueprint*>& Out)
	{
		TArray<TPair<UClass*, FAssetData>> Candidates;
		CollectGeneratedAssets(Prefix, Candidates);

		// **하나씩 열면서 어디까지 왔는지 보여 준다.** 여기서 여는 것은 이제 우리 것뿐이라 전보다 훨씬 적지만,
		// 그래도 몇 초는 걸린다 — 멈춘 것처럼 보이는 것과 몇 개 남았는지 보이는 것은 아주 다르다.
		FScopedSlowTask Task(static_cast<float>(Candidates.Num()), LOCTEXT("LoadingWidgets", "위젯 블루프린트를 읽는 중"));
		// 금방 끝나면 창을 띄우지 않는다. 깜빡이는 창이 더 거슬린다.
		Task.MakeDialogDelayed(0.5f);
		for (const TPair<UClass*, FAssetData>& Candidate : Candidates)
		{
			Task.EnterProgressFrame(1.f, FText::FromName(Candidate.Value.AssetName));
			if (UWidgetBlueprint* Blueprint = Cast<UWidgetBlueprint>(Candidate.Value.GetAsset()))
			{
				Out.Add(Candidate.Key, Blueprint);
			}
		}
	}

	/**
	 * **위젯 하나를 검사한다.** 화면에서 눈으로 찾던 종류의 문제를 미리 찾아 준다.
	 *
	 * 자동 배치는 규칙대로 짜지만, 사람이 디자이너에서 손대는 순간 규칙 밖으로 나갈 수 있다. 그때 생기는 문제는
	 * 대개 **화면에 띄워 봐야** 보인다 — 겹쳐 쌓이거나, 크기가 0이거나, 이름이 틀려 기능이 안 이어지거나.
	 * 이 검사는 그것을 목록으로 만들어 준다.
	 */
	/** 레이아웃 명세 파일 경로(없으면 빈 문자열). 아래에서 정의한다 — 검사가 먼저 나온다. */
	FString FindLayoutFile(const UClass* Parent);

	int32 CheckOne(UWidgetBlueprint* Blueprint, TArray<FString>& OutProblems)
	{
		UClass* Parent = Blueprint->ParentClass;
		UWidgetTree* Tree = Blueprint->WidgetTree;
		if (!Parent || !Tree)
		{
			return 0;
		}
		const FString Name = Blueprint->GetName();
		const int32 Before = OutProblems.Num();

		// ---- 1. 루트가 제 크기를 아는가
		UWidget* Root = Tree->RootWidget;
		if (!Root)
		{
			OutProblems.Add(FString::Printf(TEXT("%s: 루트가 없다 — `WB.Relayout`"), *Name));
			return OutProblems.Num() - Before;
		}
		// **명세가 있으면 루트는 명세가 정한다.** 첫 줄에 `Border`를 쓴 것은 그러려고 쓴 것이다.
		const bool bHasSpec = !FindLayoutFile(Parent).IsEmpty();
		if (UClass* Wanted = bHasSpec ? nullptr : PickRootClass(Parent); Wanted && Root->GetClass() != Wanted)
		{
			// 캔버스 루트인데 캔버스가 필요 없는 위젯이면, 부모 안에서 높이 0이 되어 겹쳐 쌓인다.
			const bool bCanvasButShouldNotBe = Root->IsA<UCanvasPanel>() && Wanted != UCanvasPanel::StaticClass();
			OutProblems.Add(FString::Printf(TEXT("%s: 루트가 %s인데 %s여야 한다%s"), *Name, *Root->GetClass()->GetName(),
			                                *Wanted->GetName(),
			                                bCanvasButShouldNotBe ? TEXT(" — **이 위젯이 다른 위젯 안에서 겹쳐 쌓인다.** `WB.Relayout`") : TEXT("")));
		}

		// ---- 2. 부모 C++이 받는 이름이 다 있는가 · 종류가 맞는가
		TSet<FName> BindNames;
		for (const FObjectProperty* Prop : BindProperties(Parent))
		{
			BindNames.Add(Prop->GetFName());
		}
		for (FObjectProperty* Prop : BindProperties(Parent))
		{
			UWidget* Found = Tree->FindWidget(Prop->GetFName());
			if (!Found)
			{
				// 명세에 안 적은 것은 **안 쓰기로 한 것**이다. 선택 바인드라 없어도 도는데,
				// 매번 경고하면 정말 빠진 것이 그 사이에 묻힌다.
				if (!bHasSpec)
				{
					OutProblems.Add(FString::Printf(TEXT("%s: `%s`가 없다 — 그 기능은 화면에 안 나온다. `WB.Scaffold`"), *Name, *Prop->GetName()));
				}
				continue;
			}
			if (!Found->IsA(Prop->PropertyClass))
			{
				OutProblems.Add(FString::Printf(TEXT("%s: `%s`가 %s인데 %s여야 한다 — 컴파일이 막힌다"), *Name, *Prop->GetName(),
				                                *Found->GetClass()->GetName(), *Prop->PropertyClass->GetName()));
			}
			if (!Found->bIsVariable)
			{
				OutProblems.Add(FString::Printf(TEXT("%s: `%s`의 `Is Variable`이 꺼져 있다 — C++이 못 찾는다"), *Name, *Prop->GetName()));
			}
		}

		// ---- 3. 화면에 안 보이거나 겹치는 위젯
		TArray<UWidget*> All;
		Tree->GetAllWidgets(All);
		// 자리 = 앵커 + 위치. 앵커가 다르면 위치 숫자가 같아도 화면에서는 다른 자리다
		// (가운데 앵커의 `0,0`은 화면 한가운데, 왼쪽 위 앵커의 `0,0`은 모서리다).
		struct FCanvasSpot
		{
			FVector2D Anchor = FVector2D::ZeroVector;
			FVector2D Position = FVector2D::ZeroVector;
			FString Name;
		};
		TArray<FCanvasSpot> CanvasSpots;
		for (UWidget* Widget : All)
		{
			if (!Widget)
			{
				continue;
			}
			// **부모가 받는 이름은 C++이 켠다.** 접혀 있는 것이 정상이다(아이콘 · 표시등은 필요할 때만 켜진다).
			// 문제는 **아무도 안 켜 줄** 위젯이 접혀 있는 경우다.
			if (Widget->GetVisibility() == ESlateVisibility::Collapsed && !BindNames.Contains(Widget->GetFName()))
			{
				OutProblems.Add(FString::Printf(TEXT("%s: `%s`가 접혀 있는데 C++이 받는 이름이 아니다 — 아무도 켜 주지 않는다"),
				                                *Name, *Widget->GetName()));
			}
			// 같은 캔버스 자리에 두 개가 겹쳐 있는가. **화면을 채우는 것(Fill)끼리는 원래 겹친다** —
			// 조준선 · 표식처럼 화면 전체에 깔리는 묶음이 그렇다. 앵커가 한 점인 것만 본다.
			if (const UCanvasPanelSlot* CanvasSlot = Cast<UCanvasPanelSlot>(Widget->Slot);
				CanvasSlot && CanvasSlot->GetAnchors().Minimum == CanvasSlot->GetAnchors().Maximum)
			{
				const FVector2D Spot = CanvasSlot->GetPosition();
				const FVector2D Anchor = CanvasSlot->GetAnchors().Minimum;
				for (const FCanvasSpot& Other : CanvasSpots)
				{
					if (FVector2D::Distance(Other.Anchor, Anchor) < 0.01f && FVector2D::Distance(Other.Position, Spot) < 2.f)
					{
						OutProblems.Add(FString::Printf(TEXT("%s: `%s`와 `%s`가 같은 자리(%.0f, %.0f)에 겹쳐 있다"),
						                                *Name, *Widget->GetName(), *Other.Name, Spot.X, Spot.Y));
						break;
					}
				}
				CanvasSpots.Add(FCanvasSpot{ Anchor, Spot, Widget->GetName() });
			}
		}

		// ---- 3-1. 자리 · 가독성
		//
		// 여기서 보는 것은 전부 **띄워 봐야 보이던** 종류다. 캔버스 숫자만으로 미리 알 수 있는 것이라
		// 사람이 매번 눈으로 찾을 이유가 없다.
		const FVector2D Screen(1920.f, 1080.f);
		for (UWidget* Widget : All)
		{
			if (!Widget)
			{
				continue;
			}

			// 글자가 너무 작으면 화면에서 못 읽는다. 9 밑은 1080p에서 거의 안 보인다.
			if (const UTextBlock* Text = Cast<UTextBlock>(Widget))
			{
				if (Text->GetFont().Size > 0 && Text->GetFont().Size < 9)
				{
					OutProblems.Add(FString::Printf(TEXT("%s: `%s`의 글자가 %d이라 화면에서 안 읽힌다"),
					                                *Name, *Widget->GetName(), Text->GetFont().Size));
				}
			}

			const UCanvasPanelSlot* CanvasSlot = Cast<UCanvasPanelSlot>(Widget->Slot);
			if (!CanvasSlot)
			{
				continue;
			}
			const FAnchors Anchors = CanvasSlot->GetAnchors();
			const FVector2D Alignment = CanvasSlot->GetAlignment();
			const FVector2D Spot = CanvasSlot->GetPosition();
			const FVector2D Size = CanvasSlot->GetSize();

			// **앵커와 정렬이 어긋나면 제 크기의 절반만큼 밀린다.**
			//
			// 가운데에 앵커를 두고 정렬을 `0,0`으로 두면, 위젯의 **왼쪽 위 모서리**가 화면 한가운데에 놓인다 —
			// 그래서 오른쪽 아래로 밀려 보인다. 가운데에 두고 싶으면 정렬도 `0.5,0.5`여야 한다.
			if (Anchors.Minimum == Anchors.Maximum && !CanvasSlot->GetAutoSize())
			{
				const FVector2D Anchor = Anchors.Minimum;
				if (!FMath::IsNearlyEqual(Anchor.X, Alignment.X, 0.01f) || !FMath::IsNearlyEqual(Anchor.Y, Alignment.Y, 0.01f))
				{
					OutProblems.Add(FString::Printf(
						TEXT("%s: `%s`의 앵커(%.2f, %.2f)와 정렬(%.2f, %.2f)이 어긋난다 — 제 크기의 절반만큼 밀려 보인다. 가운데에 두려면 둘 다 0.5"),
						*Name, *Widget->GetName(), Anchor.X, Anchor.Y, Alignment.X, Alignment.Y));
				}
			}

			// 크기가 0인 위젯은 자리를 차지하지 않는다 — 넣어 놓고 안 보인다고 찾게 된다.
			if (!CanvasSlot->GetAutoSize() && (Size.X <= 0.f || Size.Y <= 0.f) && Anchors.Minimum == Anchors.Maximum)
			{
				OutProblems.Add(FString::Printf(TEXT("%s: `%s`의 크기가 (%.0f, %.0f)이라 안 보인다"),
				                                *Name, *Widget->GetName(), Size.X, Size.Y));
			}

			// 화면 밖. 앵커가 한 점일 때만 셀 수 있다(Fill은 화면을 따라간다).
			if (Anchors.Minimum == Anchors.Maximum)
			{
				const FVector2D TopLeft = Anchors.Minimum * Screen + Spot - Alignment * Size;
				const FVector2D BottomRight = TopLeft + Size;
				if (BottomRight.X < 0.f || BottomRight.Y < 0.f || TopLeft.X > Screen.X || TopLeft.Y > Screen.Y)
				{
					OutProblems.Add(FString::Printf(TEXT("%s: `%s`가 1920×1080 밖에 있다(%.0f, %.0f)"),
					                                *Name, *Widget->GetName(), TopLeft.X, TopLeft.Y));
				}
			}
		}

		// ---- 3-2. `WBFill`이 시킨 조각이 실제로 들어 있는가
		//
		// HUD는 조각을 여럿 안고 있는데, 그중 하나가 빠져도 **화면에는 그냥 안 보일 뿐**이다.
		// 무엇이 빠졌는지 화면만 봐서는 알 수가 없으므로 여기서 세어 준다.
		for (TFieldIterator<FObjectProperty> It(Parent); It; ++It)
		{
			const FString FillList = Meta(*It, TEXT("WBFill"));
			if (FillList.IsEmpty())
			{
				continue;
			}
			TArray<FString> Wanted;
			FillList.ParseIntoArray(Wanted, TEXT(","), true);
			for (FString Each : Wanted)
			{
				Each.TrimStartAndEndInline();
				const UClass* Child = ResolveClass(Each, UUserWidget::StaticClass());
				const FString ChildName = TEXT("Auto_") + (Child ? ShortName(Child) : Each);
				if (!Tree->FindWidget(FName(*ChildName)))
				{
					OutProblems.Add(FString::Printf(TEXT("%s: `%s`가 `%s` 안에 없다 — 그 조각은 화면에 안 나온다. `WB.AutoAll` 뒤 `WB.RelayoutAll`"),
					                                *Name, *Each, *It->GetName()));
				}
			}
		}

		// ---- 4. 줄 클래스가 비어 있는가(목록이 영영 비어 보인다)
		if (UObject* Defaults = Blueprint->GeneratedClass ? Blueprint->GeneratedClass->GetDefaultObject() : nullptr)
		{
			for (TFieldIterator<FClassProperty> It(Blueprint->GeneratedClass); It; ++It)
			{
				if (!It->HasAnyPropertyFlags(CPF_Edit) || !It->MetaClass || !It->MetaClass->IsChildOf(UUserWidget::StaticClass()))
				{
					continue;
				}
				const UClass* Value = Cast<UClass>(It->GetObjectPropertyValue_InContainer(Defaults));
				if (!Value || Value->HasAnyClassFlags(CLASS_Abstract))
				{
					OutProblems.Add(FString::Printf(TEXT("%s: `%s`가 비어 있다 — 그 목록은 언제나 비어 보인다. `WB.AutoAll`이 채운다"),
					                                *Name, *It->GetName()));
				}
			}
		}

		return OutProblems.Num() - Before;
	}

	/**
	 * **줄 클래스가 왜 안 채워졌나.** 네 단계를 하나씩 찍는다.
	 *
	 * `WB.AutoAll`을 돌려도 `줄 클래스가 비어 있다`가 그대로일 때, 어디서 끊겼는지 알 방법이 없었다 —
	 * 블루프린트가 없는 건지, 부모가 어긋난 건지, 후보를 못 찾은 건지, 넣고도 저장이 안 된 건지.
	 */
	void WhyEmpty(const FString& Prefix)
	{
		TMap<UClass*, UWidgetBlueprint*> Found;
		CollectGenerated(ResolvePrefix(Prefix), Found);
		Say(FString::Printf(TEXT("위젯 %d개를 본다."), Found.Num()));

		int32 Holes = 0;
		for (const TPair<UClass*, UWidgetBlueprint*>& Pair : Found)
		{
			UObject* Defaults = Pair.Value->GeneratedClass ? Pair.Value->GeneratedClass->GetDefaultObject() : nullptr;
			if (!Defaults)
			{
				Warn(FString::Printf(TEXT("%s: 컴파일된 클래스가 없다 — 블루프린트를 열어 컴파일해라"), *Pair.Value->GetName()));
				++Holes;
				continue;
			}
			for (TFieldIterator<FClassProperty> It(Pair.Value->GeneratedClass); It; ++It)
			{
				if (!It->HasAnyPropertyFlags(CPF_Edit) || !It->MetaClass
					|| !It->MetaClass->IsChildOf(UUserWidget::StaticClass()))
				{
					continue;
				}
				const UClass* Value = Cast<UClass>(It->GetObjectPropertyValue_InContainer(Defaults));
				if (Value && !Value->HasAnyClassFlags(CLASS_Abstract))
				{
					continue;
				}
				++Holes;
				Say(FString::Printf(TEXT("── %s.%s (원하는 부모: %s)"), *Pair.Value->GetName(), *It->GetName(),
				                    *It->MetaClass->GetName()));

				// 1. 그 부모로 만든 위젯 블루프린트가 세상에 있나
				UClass* Concrete = FindWidgetBlueprintClassFor(It->MetaClass);
				if (!Concrete)
				{
					Warn(TEXT("   1) 그 부모로 만든 위젯 블루프린트를 못 찾았다 — `WB.AutoAll`이 만들어야 한다"));
					// 이름만이라도 있는지 본다. 있는데 못 찾는 것과 아예 없는 것은 고칠 곳이 다르다.
					TArray<FAssetData> Assets;
					Registry().GetAssetsByClass(UWidgetBlueprint::StaticClass()->GetClassPathName(), Assets, true);
					for (const FAssetData& Asset : Assets)
					{
						FString Tag;
						if (Asset.GetTagValue(FName(TEXT("ParentClass")), Tag)
							&& Tag.Contains(It->MetaClass->GetName()))
						{
							Warn(FString::Printf(TEXT("   ※ 그런데 `%s`의 부모 태그가 그 클래스다 — 에셋은 있는데 못 읽었다(컴파일 안 됨?)"),
							                     *Asset.AssetName.ToString()));
						}
					}
					continue;
				}
				Say(FString::Printf(TEXT("   1) 후보 찾음: %s"), *Concrete->GetName()));

				// 2. 넣을 수 있는 종류인가
				if (Concrete->HasAnyClassFlags(CLASS_Abstract))
				{
					Warn(TEXT("   2) 후보가 추상 클래스다 — 넣어도 만들 수 없다"));
					continue;
				}
				if (!Concrete->IsChildOf(It->MetaClass))
				{
					Warn(FString::Printf(TEXT("   2) 후보의 부모가 다르다(%s) — 그 자리에 못 넣는다"), *Concrete->GetName()));
					continue;
				}

				// 3. 지금 넣어 본다.
				Defaults->Modify();
				It->SetObjectPropertyValue_InContainer(Defaults, Concrete);
				Touch(Pair.Value, false);
				Say(TEXT("   3) 넣었다. 저장까지 끝나면 다음 판부터 보인다"));
			}
		}
		if (Holes == 0)
		{
			Say(TEXT("빈 줄 클래스가 없다. 화면에 그래도 경고가 뜨면 그 위젯이 HUD 안에 없는 것이다 — `WB.CheckAll`."));
		}
	}

	/** 접두어로 만든 위젯 전부를 검사한다. */
	void CheckAll(const FString& Prefix)
	{
		TMap<UClass*, UWidgetBlueprint*> Found;
		CollectGenerated(ResolvePrefix(Prefix), Found);
		if (Found.Num() == 0)
		{
			Warn(TEXT("검사할 위젯 블루프린트가 없다 — 먼저 `WB.AutoAll`."));
			return;
		}
		TArray<FString> Problems;
		for (const TPair<UClass*, UWidgetBlueprint*>& Pair : Found)
		{
			CheckOne(Pair.Value, Problems);
		}
		if (Problems.Num() == 0)
		{
			Say(FString::Printf(TEXT("검사: 위젯 %d개 — 문제 없음."), Found.Num()));
			return;
		}
		Say(FString::Printf(TEXT("검사: 위젯 %d개에서 문제 %d개"), Found.Num(), Problems.Num()));
		for (const FString& Problem : Problems)
		{
			Warn(TEXT("  ") + Problem);
		}
	}

	void LinkAndSave(const TMap<UClass*, UWidgetBlueprint*>& Made, const TCHAR* Title);
}

#undef LOCTEXT_NAMESPACE
