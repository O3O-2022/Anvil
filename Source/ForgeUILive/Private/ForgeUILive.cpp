// Forge UI Live — 떠 있는 위젯 인스턴스의 트리에 `.layout` 명세를 제자리에서 다시 입힌다(쓰는 법 · 갈고리는 `ForgeUILive.h`).
//
// 왜: UI 한 바퀴가 "명세 고침 → 헤드리스 에디터로 WBP 다시 입힘(84초) → 게임 새로 띄움(1 ~ 3분) → 사진"이라 고칠 때마다 몇 분씩 들었다
// (CombatBox 2026-11-17 "HTML 고치듯 바로 보이게"). 여기서는 떠 있는 위젯의 트리에 같은 명세를 입힌다 — WBP 에셋은 안 건드린다.
// 다 고친 뒤 한 번만 `forge.py uibake`가 에셋에 굽는다.
//
// **칸 규칙은 `ForgeLayoutRules`(Widget Builder가 구울 때 쓰는 그 함수)** — 미리보기와 구운 WBP가 같은 코드를 지난다. 일부러 다른 것:
//   - `style=`의 색 · 글꼴은 게임 갈고리(`ApplyStyle` · `AfterApply`)에 맡긴다 — 게임 테마가 이름(`L_<style>`)으로 다시 칠하는 쪽이 많다
//   - `text=`는 번역 키 없이 글자 그대로(미리보기라서). 굽는 쪽이 번역 키를 단다
//   - C++이 판 도중에 넣은 줄(목록 줄 같은 `CreateWidget`)은 떼지 않는다 — 에셋에 있던 위젯과 여기서 만든 것만 다시 짠다
// (이 파일은 CombatBox `CBUILive.cpp`(커밋 c2bf1036e)를 옮긴 것이다.)

#include "ForgeUILive.h"

#include "Blueprint/GameViewportSubsystem.h"
#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetBlueprintGeneratedClass.h"
#include "Blueprint/WidgetTree.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/Image.h"
#include "Components/PanelWidget.h"
#include "Components/ProgressBar.h"
#include "Components/ScrollBox.h"
#include "Components/SizeBox.h"
#include "Components/Spacer.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Containers/Ticker.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformProcess.h"
#include "Misc/CommandLine.h"
#include "Misc/CoreDelegates.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "UnrealClient.h"
#include "UObject/UObjectIterator.h"

DEFINE_LOG_CATEGORY_STATIC(LogForgeUILive, Log, All);

namespace ForgeUILiveImpl
{
	using ForgeLayout::FLine;
	using ForgeLayout::MarginFrom;
	using ForgeLayout::ParseLine;

	UTextBlock* FindLabelIn(UWidget* Widget)
	{
		if (UTextBlock* Text = Cast<UTextBlock>(Widget))
		{
			return Text;
		}
		if (UPanelWidget* Panel = Cast<UPanelWidget>(Widget))
		{
			for (int32 Index = 0; Index < Panel->GetChildrenCount(); ++Index)
			{
				if (UTextBlock* Found = FindLabelIn(Panel->GetChildAt(Index)))
				{
					return Found;
				}
			}
		}
		return nullptr;
	}

	/** 이 판에서 만든 위젯 — 다음 저장 때 다시 짤 대상(에셋 원형에는 이름이 없으니 따로 센다) */
	TSet<TWeakObjectPtr<UWidget>>& Created()
	{
		static TSet<TWeakObjectPtr<UWidget>> Set;
		return Set;
	}

	template <typename T>
	T* NewPart(UWidgetTree* Tree, UClass* Class, const FString& BaseName)
	{
		T* Widget = Tree->ConstructWidget<T>(Class, MakeUniqueObjectName(Tree, Class, FName(*BaseName)));
		if (Widget)
		{
			Created().Add(Widget);
		}
		return Widget;
	}

	void ApplyOptions(UWidget* Widget, const FLine& Line, bool bOuter, TArray<FString>& Problems)
	{
		if (!Widget)
		{
			return;
		}
		// 칸 값 — 구울 때(Widget Builder `ApplyLayoutOptions`)와 같은 함수
		ForgeLayout::ApplySlotRules(Widget, Line, bOuter, Problems);
		if (const FString* Style = Line.Options.Find(TEXT("style")); Style && FForgeUILive::Hooks().ApplyStyle)
		{
			FForgeUILive::Hooks().ApplyStyle(Widget, *Style);
		}
		if (const FString* Literal = Line.Options.Find(TEXT("text")))
		{
			if (UTextBlock* Text = Cast<UTextBlock>(Widget))
			{
				Text->SetText(FText::FromString(*Literal));
			}
			else if (UButton* Button = Cast<UButton>(Widget))
			{
				UTextBlock* Label = FindLabelIn(Button);
				if (!Label)
				{
					if (UWidgetTree* Tree = Button->GetTypedOuter<UWidgetTree>())
					{
						Label = NewPart<UTextBlock>(Tree, UTextBlock::StaticClass(), Button->GetName() + TEXT("_Label"));
						Button->AddChild(Label);
					}
				}
				if (Label)
				{
					Label->SetText(FText::FromString(*Literal));
				}
			}
		}
		if (Line.Flags.Contains(TEXT("hidden")))
		{
			Widget->SetVisibility(ESlateVisibility::Collapsed);
		}
		else if (Widget->GetVisibility() == ESlateVisibility::Collapsed && bOuter)
		{
			// Forge와 같이 `hidden`을 지우면 다시 보인다. 단 C++이 판 도중 접은 것일 수도 있어(빈 목록 안내 등) — 미리보기 채우기가 다시 정한다
			Widget->SetVisibility(ESlateVisibility::Visible);
		}
		if (UTextBlock* Wrapped = Cast<UTextBlock>(Widget))
		{
			Wrapped->SetAutoWrapText(Line.Flags.Contains(TEXT("wrap")));
		}
		if (const FString* Pad = Line.Options.Find(TEXT("pad")))
		{
			if (UBorder* Border = Cast<UBorder>(Widget))
			{
				Border->SetPadding(MarginFrom(*Pad));
			}
		}
	}

	UWidget* WrapSize(UWidgetTree* Tree, UWidget* Widget, const FLine& Line)
	{
		const FString* Width = Line.Options.Find(TEXT("width"));
		const FString* Height = Line.Options.Find(TEXT("height"));
		const FString* MinWidth = Line.Options.Find(TEXT("minwidth"));
		const FString* MinHeight = Line.Options.Find(TEXT("minheight"));
		if (!Width && !Height && !MinWidth && !MinHeight)
		{
			return Widget;
		}
		USizeBox* Box = NewPart<USizeBox>(Tree, USizeBox::StaticClass(), Widget->GetName() + TEXT("_Size"));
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

	/** WBP 이름 → 생성 클래스. 런타임에는 위젯 블루프린트 에셋이 없으니 애셋 목록에서 이름으로 찾아 `_C`를 읽는다 */
	UClass* FindWidgetClassByName(const FString& Name)
	{
		if (Name.StartsWith(TEXT("/")))
		{
			const FString Path = Name.EndsWith(TEXT("_C")) ? Name : FString::Printf(TEXT("%s.%s_C"), *Name, *FPaths::GetBaseFilename(Name));
			return LoadClass<UUserWidget>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
		}
		// 게임이 알려 준 폴더를 먼저(한 번 읽기) — 애셋 목록을 다 훑는 것보다 빠르다
		for (const FString& Folder : FForgeUILive::Hooks().WidgetFolders)
		{
			if (UClass* InFolder = LoadClass<UUserWidget>(nullptr, *FString::Printf(TEXT("%s/%s.%s_C"), *Folder, *Name, *Name), nullptr, LOAD_NoWarn | LOAD_Quiet))
			{
				return InFolder;
			}
		}
		IAssetRegistry& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
		TArray<FAssetData> Assets;
		if (Assets.Num() == 0)
		{
			FARFilter Filter;
			Filter.ClassPaths.Add(FTopLevelAssetPath(FName(TEXT("/Script/UMGEditor")), FName(TEXT("WidgetBlueprint"))));
			Filter.bRecursiveClasses = true;
			Registry.GetAssets(Filter, Assets);
			Assets.RemoveAll([&Name](const FAssetData& A) { return A.AssetName.ToString() != Name; });
		}
		for (const FAssetData& Asset : Assets)
		{
			const FString Path = FString::Printf(TEXT("%s.%s_C"), *Asset.PackageName.ToString(), *Asset.AssetName.ToString());
			if (UClass* Found = LoadClass<UUserWidget>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet))
			{
				return Found;
			}
		}
		return nullptr;
	}

	/** 이 C++ 부모를 받는 WBP 클래스(Forge `FindWidgetBlueprintClassFor`의 런타임판) */
	UClass* FindWidgetClassFor(UClass* Base)
	{
		IAssetRegistry& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
		FARFilter Filter;
		Filter.ClassPaths.Add(FTopLevelAssetPath(FName(TEXT("/Script/UMGEditor")), FName(TEXT("WidgetBlueprint"))));
		Filter.bRecursiveClasses = true;
		TArray<FAssetData> Assets;
		Registry.GetAssets(Filter, Assets);
		UClass* ChildMatch = nullptr;
		for (const FAssetData& Asset : Assets)
		{
			FString Tag;
			if (!Asset.GetTagValue(FName(TEXT("ParentClass")), Tag))
			{
				continue;
			}
			const UClass* Parent = FindObject<UClass>(nullptr, *FPackageName::ExportTextPathToObjectPath(Tag));
			if (!Parent || !Parent->IsChildOf(Base))
			{
				continue;
			}
			UClass* Generated = LoadClass<UUserWidget>(nullptr, *FString::Printf(TEXT("%s.%s_C"), *Asset.PackageName.ToString(), *Asset.AssetName.ToString()), nullptr, LOAD_NoWarn | LOAD_Quiet);
			if (Generated && Parent == Base)
			{
				return Generated;
			}
			ChildMatch = ChildMatch ? ChildMatch : Generated;
		}
		return ChildMatch;
	}

	UClass* ResolveClass(const FString& In, UClass* Base)
	{
		UClass* Found = nullptr;
		if (In.StartsWith(TEXT("/")))
		{
			Found = LoadObject<UClass>(nullptr, *In, nullptr, LOAD_NoWarn | LOAD_Quiet);
		}
		else if (!In.IsEmpty())
		{
			Found = FindFirstObject<UClass>(*In, EFindFirstObjectOptions::NativeFirst);
			if (!Found && In.Len() > 1 && (In[0] == TEXT('U') || In[0] == TEXT('A')) && FChar::IsUpper(In[1]))
			{
				Found = FindFirstObject<UClass>(*In.Mid(1), EFindFirstObjectOptions::NativeFirst);
			}
		}
		if (!Found)
		{
			Found = FindWidgetClassByName(In);
		}
		return (Found && (!Base || Found->IsChildOf(Base))) ? Found : nullptr;
	}

	UClass* ClassFor(const FString& Token)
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

	FString Meta(const FProperty* Property, const TCHAR* Key)
	{
#if WITH_METADATA
		return Property && Property->HasMetaData(Key) ? Property->GetMetaData(Key) : FString();
#else
		return FString();
#endif
	}

	UClass* PickConcreteClass(UClass* Declared, const FString& Name, const FString& ClassHint)
	{
		if (!ClassHint.IsEmpty())
		{
			if (UClass* Hinted = ResolveClass(ClassHint, Declared); Hinted && !Hinted->HasAnyClassFlags(CLASS_Abstract))
			{
				return Hinted;
			}
		}
		if (Declared->IsChildOf(UUserWidget::StaticClass()))
		{
			if (UClass* FromBlueprint = FindWidgetClassFor(Declared))
			{
				return FromBlueprint;
			}
			return Declared->HasAnyClassFlags(CLASS_Abstract) ? nullptr : Declared;
		}
		if (!Declared->HasAnyClassFlags(CLASS_Abstract) && Declared != UWidget::StaticClass())
		{
			return Declared;
		}
		if (Declared->IsChildOf(UPanelWidget::StaticClass()))
		{
			return UVerticalBox::StaticClass();
		}
		const FString Lower = Name.ToLower();
		if (Lower.Contains(TEXT("group")) || Lower.Contains(TEXT("container")))
		{
			return UVerticalBox::StaticClass();
		}
		if (Lower.EndsWith(TEXT("text")))
		{
			return UTextBlock::StaticClass();
		}
		if (Lower.Contains(TEXT("area")))
		{
			return UBorder::StaticClass();
		}
		return UImage::StaticClass();
	}

	/** WBP의 C++ 부모(명세 파일 이름 = 그 클래스 이름) */
	UClass* NativeParent(UClass* Class)
	{
		while (Class && !Class->HasAnyClassFlags(CLASS_Native))
		{
			Class = Class->GetSuperClass();
		}
		return Class;
	}

	/** C++이 이름으로 받는 위젯 변수(BindWidget · BindWidgetOptional). 메타가 없는 빌드(패키지)에서는 C++의 위젯 변수 전부 */
	TArray<FObjectProperty*> BindProperties(UClass* Parent)
	{
		TArray<FObjectProperty*> Out;
		for (UClass* Class = Parent; Class && Class != UUserWidget::StaticClass(); Class = Class->GetSuperClass())
		{
			for (TFieldIterator<FObjectProperty> It(Class, EFieldIteratorFlags::ExcludeSuper); It; ++It)
			{
				if (!It->PropertyClass || !It->PropertyClass->IsChildOf(UWidget::StaticClass()))
				{
					continue;
				}
#if WITH_METADATA
				if (!It->HasMetaData(TEXT("BindWidget")) && !It->HasMetaData(TEXT("BindWidgetOptional")))
				{
					continue;
				}
#endif
				Out.Add(*It);
			}
		}
		return Out;
	}

	FString LayoutPathFor(UClass* WidgetClass)
	{
		const UClass* Parent = NativeParent(WidgetClass);
		const FString& Dir = FForgeUILive::Hooks().LayoutDir;
		return Parent ? FPaths::ConvertRelativePathToFull((Dir.IsEmpty() ? FPaths::ProjectConfigDir() / TEXT("UI") : Dir) / (Parent->GetName() + TEXT(".layout"))) : FString();
	}

	struct FApplyResult
	{
		int32 Placed = -1;
		bool bRootSwapped = false;
		TArray<FString> Problems;
	};

	/**
	 * **떠 있는 위젯 인스턴스의 트리에 명세를 입힌다.** Forge `ApplyLayoutFile`과 같은 차례: 다 떼어 놓고 → 이름 붙은 것은 다시 쓰고 →
	 * 나머지는 새로 만들어 깊이대로 붙인다. 살아 있는 패널에 붙이고 떼면 슬레이트도 따라 바뀐다(`OnSlotAdded/Removed`) — 위젯을 다시 세울 필요가 없다.
	 */
	FApplyResult ApplyLayout(UUserWidget* Owner, const FString& Text)
	{
		FApplyResult Result;
		UWidgetTree* Tree = Owner ? Owner->WidgetTree.Get() : nullptr;
		UClass* Parent = Owner ? NativeParent(Owner->GetClass()) : nullptr;
		if (!Tree || !Parent)
		{
			Result.Problems.Add(TEXT("트리 · C++ 부모가 없다"));
			return Result;
		}

		// 에셋에 있던 위젯(원형 트리에 그 이름이 있다) · 앞서 여기서 만든 것만 다시 짠다. C++이 판 도중 넣은 줄은 제자리에 둔다
		const UWidgetBlueprintGeneratedClass* Generated = Cast<UWidgetBlueprintGeneratedClass>(Owner->GetClass());
		const UWidgetTree* Archetype = Generated ? Generated->GetWidgetTreeArchetype() : nullptr;
		auto IsStatic = [Archetype](UWidget* Widget)
		{
			return Created().Contains(Widget) || (Archetype && Archetype->FindWidget(Widget->GetFName()) != nullptr);
		};

		TArray<UWidget*> Everything;
		TFunction<void(UWidget*)> Gather = [&](UWidget* Widget)
		{
			if (!Widget || Everything.Contains(Widget))
			{
				return;
			}
			Everything.Add(Widget);
			if (UPanelWidget* Panel = Cast<UPanelWidget>(Widget))
			{
				for (int32 Index = 0; Index < Panel->GetChildrenCount(); ++Index)
				{
					Gather(Panel->GetChildAt(Index));
				}
			}
		};
		Gather(Tree->RootWidget);

		TMap<FName, UWidget*> InTree;
		for (UWidget* Widget : Everything)
		{
			InTree.FindOrAdd(Widget->GetFName(), Widget);
		}
		TMap<FName, FObjectProperty*> Props;
		for (FObjectProperty* Prop : BindProperties(Parent))
		{
			Props.Add(Prop->GetFName(), Prop);
			// 트리 밖에 떨어져 있어도(앞 판에서 명세에 없던 것) 변수가 쥐고 있으면 다시 쓴다
			if (!InTree.Contains(Prop->GetFName()))
			{
				if (UWidget* Held = Cast<UWidget>(Prop->GetObjectPropertyValue_InContainer(Owner)))
				{
					InTree.Add(Prop->GetFName(), Held);
				}
			}
		}

		UWidget* const OldRoot = Tree->RootWidget;
		for (UWidget* Widget : Everything)
		{
			if (Widget != OldRoot && IsStatic(Widget) && Widget->GetParent())
			{
				Widget->RemoveFromParent();
			}
		}
		TMap<FName, UWidget*> Named;
		for (const TPair<FName, FObjectProperty*>& Pair : Props)
		{
			if (UWidget** Found = InTree.Find(Pair.Key))
			{
				(*Found)->RemoveFromParent();
				Named.Add(Pair.Key, *Found);
			}
		}

		TArray<FString> Lines;
		Text.ParseIntoArrayLines(Lines, false);
		TArray<UPanelWidget*> Stack;
		Result.Placed = 0;
		for (const FString& Raw : Lines)
		{
			FLine Line;
			if (!ParseLine(Raw, Line))
			{
				continue;
			}
			UWidget* Widget = nullptr;
			const FName AsName(*Line.Token);
			FObjectProperty* const* Prop = Props.Find(AsName);
			if (UWidget** Existing = Named.Find(AsName))
			{
				Widget = *Existing;
				if (Prop)
				{
					UClass* Wanted = PickConcreteClass((*Prop)->PropertyClass, Line.Token, Meta(*Prop, TEXT("WBClass")));
					if (Wanted && !Widget->IsA(Wanted))
					{
						Result.Problems.Add(FString::Printf(TEXT("`%s` 종류가 %s → %s — 굽기 전까지는 예전 종류로 보인다"), *Line.Token, *Widget->GetClass()->GetName(), *Wanted->GetName()));
					}
				}
			}
			else if (Prop)
			{
				// C++이 받기로 한 이름인데 WBP에 아직 없다 — 이 판에서 만들어 변수에도 넣는다(굽기 전 미리보기)
				if (UClass* Wanted = PickConcreteClass((*Prop)->PropertyClass, Line.Token, Meta(*Prop, TEXT("WBClass"))))
				{
					if (UObject* Leftover = StaticFindObjectFast(UObject::StaticClass(), Tree, AsName))
					{
						Leftover->Rename(*MakeUniqueObjectName(GetTransientPackage(), Leftover->GetClass(), AsName).ToString(), GetTransientPackage(), REN_DontCreateRedirectors | REN_DoNotDirty);
					}
					Widget = Wanted->IsChildOf(UUserWidget::StaticClass()) ? Tree->ConstructWidget<UUserWidget>(Wanted, AsName) : Tree->ConstructWidget<UWidget>(Wanted, AsName);
					if (Widget)
					{
						Created().Add(Widget);
						(*Prop)->SetObjectPropertyValue_InContainer(Owner, Widget);
						Named.Add(AsName, Widget);
					}
				}
			}
			else if (UClass* Class = ClassFor(Line.Token))
			{
				// 첫 줄(루트)이 같은 종류면 옛 루트를 그대로 쓴다 — 루트를 바꾸면 위젯의 슬레이트를 통째로 다시 세워야 한다
				if (Stack.Num() == 0 && Line.Indent == 0 && OldRoot && OldRoot->GetClass() == Class)
				{
					Widget = OldRoot;
				}
				else
				{
					const FString BaseName = ForgeLayout::LiteralBaseName(Line);
					Widget = Class->IsChildOf(UUserWidget::StaticClass()) ? NewPart<UUserWidget>(Tree, Class, BaseName) : NewPart<UWidget>(Tree, Class, BaseName);
				}
			}
			if (!Widget)
			{
				Result.Problems.Add(FString::Printf(TEXT("`%s`를 만들 수 없다(이름도 종류도 아니다)"), *Line.Token));
				continue;
			}

			Stack.SetNum(FMath::Min(Stack.Num(), Line.Indent), EAllowShrinking::No);
			if (Stack.Num() == 0)
			{
				UPanelWidget* AsPanel = Cast<UPanelWidget>(Widget);
				if (!AsPanel)
				{
					Result.Problems.Add(FString::Printf(TEXT("첫 줄(`%s`)은 담을 수 있는 것이어야 한다"), *Line.Token));
					continue;
				}
				if (Tree->RootWidget != AsPanel)
				{
					Tree->RootWidget = AsPanel;
					Result.bRootSwapped = true;
				}
				Stack.Add(AsPanel);
				++Result.Placed;
				continue;
			}
			UPanelWidget* Into = Stack.Last();
			if (Into->IsA<UButton>())
			{
				for (int32 Child = Into->GetChildrenCount() - 1; Child >= 0; --Child)
				{
					UWidget* Existing = Into->GetChildAt(Child);
					if (Existing && Existing != Widget && Existing->GetName().Contains(TEXT("_Label")))
					{
						Existing->RemoveFromParent();
					}
				}
			}
			UWidget* ToAttach = WrapSize(Tree, Widget, Line);
			if (Line.Flags.Contains(TEXT("scroll")) || Line.Flags.Contains(TEXT("hscroll")))
			{
				UScrollBox* Scroll = NewPart<UScrollBox>(Tree, UScrollBox::StaticClass(), Widget->GetName() + TEXT("_Scroll"));
				Scroll->SetOrientation(Line.Flags.Contains(TEXT("hscroll")) ? Orient_Horizontal : Orient_Vertical);
				Scroll->AddChild(ToAttach);
				ToAttach = Scroll;
			}
			if (!Into->CanAddMoreChildren())
			{
				Result.Problems.Add(FString::Printf(TEXT("`%s`는 아이를 하나만 담는다(이미 차 있음) — `%s`를 못 넣었다"), *Into->GetName(), *Line.Token));
				continue;
			}
			// Widget Builder `Attach`와 같은 기본값 — 명세가 안 적은 칸 값이 굽은 것과 같게
			ForgeLayout::ApplyAttachDefaults(Into->AddChild(ToAttach), Into->GetChildrenCount());
			ApplyOptions(ToAttach, Line, true, Result.Problems);
			if (ToAttach != Widget)
			{
				ApplyOptions(Widget, Line, false, Result.Problems);
			}
			++Result.Placed;
			if (UPanelWidget* AsPanel = Cast<UPanelWidget>(Widget))
			{
				Stack.Add(AsPanel);
			}
		}
		for (const TPair<FName, UWidget*>& Pair : Named)
		{
			if (Pair.Value && !Pair.Value->GetParent() && Tree->RootWidget != Pair.Value)
			{
				if (UPanelWidget* Root = Cast<UPanelWidget>(Tree->RootWidget); Root && Root->CanAddMoreChildren())
				{
					Root->AddChild(Pair.Value);
					Result.Problems.Add(FString::Printf(TEXT("`%s`가 명세에 없다 — 루트에 그냥 담았다(굽기도 같다)"), *Pair.Key.ToString()));
				}
			}
		}
		return Result;
	}

	// ================================================================ 감시 · 명령

	struct FWatch
	{
		TWeakObjectPtr<UClass> Class;
		FString LayoutPath;
		FDateTime Stamp;
		/** 이 명령이 열었다(미리보기를 채운다) · 아니면 HUD가 띄운 것을 제자리에서 */
		bool bOpenedHere = false;
		TWeakObjectPtr<UUserWidget> Opened;
	};

	struct FState
	{
		TArray<FWatch> Watches;
		FString Dir;          // -ForgeUILive=<폴더> — forge.py가 명령 파일을 넣는다
		bool bTicking = false;
		bool bReadyWritten = false;
		int32 Reloads = 0;
		/** 마지막 `res`가 부탁한 해상도 — 사진은 뷰포트가 이 크기가 된 뒤에 */
		FIntPoint WantRes = FIntPoint::ZeroValue;
	};

	FState& State()
	{
		static FState S;
		return S;
	}

	UWorld* GameWorld()
	{
		if (!GEngine)
		{
			return nullptr;
		}
		for (const FWorldContext& Context : GEngine->GetWorldContexts())
		{
			if (Context.WorldType == EWorldType::Game || Context.WorldType == EWorldType::PIE)
			{
				if (Context.World())
				{
					return Context.World();
				}
			}
		}
		return nullptr;
	}

	void WriteFile(const FString& Name, const FString& Text)
	{
		if (!State().Dir.IsEmpty())
		{
			FFileHelper::SaveStringToFile(Text, *(State().Dir / Name), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
		}
	}

	void Note(const FString& Text)
	{
		UE_LOG(LogForgeUILive, Display, TEXT("FORGEUILIVE %s"), *Text);
		if (!State().Dir.IsEmpty())
		{
			// forge.py가 읽는 짧은 기록(엔진 로그는 판마다 크다)
			const FString Line = FString::Printf(TEXT("%s %s\n"), *FDateTime::Now().ToString(TEXT("%H:%M:%S")), *Text);
			FFileHelper::SaveStringToFile(Line, *(State().Dir / TEXT("events.txt")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM, &IFileManager::Get(), FILEWRITE_Append);
		}
	}

	TArray<UUserWidget*> LiveInstances(UClass* Class, UWorld* World)
	{
		TArray<UUserWidget*> Out;
		for (TObjectIterator<UUserWidget> It; It; ++It)
		{
			if (It->GetClass() == Class && !It->HasAnyFlags(RF_ClassDefaultObject) && It->GetWorld() == World && (It->IsInViewport() || It->GetParent()))
			{
				Out.Add(*It);
			}
		}
		return Out;
	}

	/** 캔버스가 아닌 조각(목록 줄 · 칸)은 화면 가운데에 제 크기로 — 가운데 놓고 사진을 찍는다 */
	void CenterPiece(UUserWidget* Widget)
	{
		if (!Widget || Cast<UCanvasPanel>(Widget->GetRootWidget()))
		{
			return;
		}
		UGameViewportSubsystem* Viewports = UGameViewportSubsystem::Get(Widget->GetWorld());
		if (!Viewports || !Viewports->IsWidgetAdded(Widget))
		{
			return;
		}
		Widget->ForceLayoutPrepass();
		const FVector2D Size = Widget->GetDesiredSize();
		FGameViewportWidgetSlot Slot = Viewports->GetWidgetSlot(Widget);
		Slot.Anchors = FAnchors(0.5f, 0.5f);
		Slot.Alignment = FVector2D(0.5f, 0.5f);
		Slot.Offsets = FMargin(0.f, 0.f, Size.X, Size.Y);
		Viewports->SetWidgetSlot(Widget, Slot);
	}

	void Relayout(FWatch& Watch, const TCHAR* Why)
	{
		UClass* Class = Watch.Class.Get();
		UWorld* World = GameWorld();
		if (!Class || !World)
		{
			return;
		}
		FString Text;
		if (!FFileHelper::LoadFileToString(Text, *Watch.LayoutPath))
		{
			Note(FString::Printf(TEXT("relayout %s FAIL read %s"), *Class->GetName(), *Watch.LayoutPath));
			return;
		}
		const double Start = FPlatformTime::Seconds();
		const TArray<UUserWidget*> Instances = LiveInstances(Class, World);
		int32 Placed = 0;
		int32 Problems = 0;
		for (UUserWidget* Widget : Instances)
		{
			/**
			 * **이 명령이 연 창은 저장할 때마다 새 인스턴스로 갈아 끼운다**(HTML 새로고침처럼). 같은 인스턴스를 제자리에서 고치면 루트 종류가 바뀐 판
			 * (Canvas → Overlay → Canvas)에 뷰포트에 다시 붙여도 화면에서 사라졌고(2026-11-17 첫 판), 앞 판의 미리보기 · 움직임 상태가 남아 사진마다 달랐다.
			 * 새 인스턴스는 아직 슬레이트가 없어 루트를 바꿔도 안전하다. HUD가 띄운 것(`live`)만 제자리에서 고친다
			 */
			if (Watch.bOpenedHere && Watch.Opened.Get() == Widget)
			{
				APlayerController* PC = World->GetFirstPlayerController();
				UUserWidget* Fresh = PC ? CreateWidget<UUserWidget>(PC, Class) : CreateWidget<UUserWidget>(World, Class);
				if (Fresh)
				{
					FApplyResult FreshResult = ApplyLayout(Fresh, Text);
					Placed = FreshResult.Placed;
					Problems = FreshResult.Problems.Num();
					for (const FString& Problem : FreshResult.Problems)
					{
						Note(FString::Printf(TEXT("problem %s %s"), *Class->GetName(), *Problem));
					}
					Widget->RemoveFromParent();
					Fresh->AddToViewport(500);
					Watch.Opened = Fresh;
					if (FForgeUILive::Hooks().AfterApply)
					{
						FForgeUILive::Hooks().AfterApply(Fresh);
					}
					if (FForgeUILive::Hooks().FillPreview)
					{
						FForgeUILive::Hooks().FillPreview(Fresh);
					}
					TWeakObjectPtr<UUserWidget> WeakFresh = Fresh;
					FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([WeakFresh](float)
					{
						CenterPiece(WeakFresh.Get());
						return false;
					}), 0.1f);
					continue;
				}
			}
			FApplyResult Result = ApplyLayout(Widget, Text);
			Placed = Result.Placed;
			Problems = Result.Problems.Num();
			for (const FString& Problem : Result.Problems)
			{
				Note(FString::Printf(TEXT("problem %s %s"), *Class->GetName(), *Problem));
			}
			const bool bOpenedHere = Watch.bOpenedHere && Watch.Opened.Get() == Widget;
			if (Result.bRootSwapped)
			{
				// 루트 종류가 바뀌면 슬레이트를 다시 세운다 — 붙인 자리(뷰포트 칸)를 기억해 다시 붙인다
				UGameViewportSubsystem* Viewports = UGameViewportSubsystem::Get(World);
				if (Viewports && Viewports->IsWidgetAdded(Widget))
				{
					const FGameViewportWidgetSlot Slot = Viewports->GetWidgetSlot(Widget);
					ULocalPlayer* Player = Widget->GetOwningLocalPlayer();
					Widget->RemoveFromParent();
					Widget->ReleaseSlateResources(true);
					if (Player)
					{
						Viewports->AddWidgetForPlayer(Widget, Player, Slot);
					}
					else
					{
						Viewports->AddWidget(Widget, Slot);
					}
				}
				else
				{
					Note(FString::Printf(TEXT("problem %s 루트 종류가 바뀌었다 — 패널 안에 든 위젯이라 다시 열어야 보인다(uilive 다시)"), *Class->GetName()));
				}
			}
			if (FForgeUILive::Hooks().AfterApply)
			{
				FForgeUILive::Hooks().AfterApply(Widget);
			}
			if (bOpenedHere)
			{
				if (FForgeUILive::Hooks().FillPreview)
				{
					FForgeUILive::Hooks().FillPreview(Widget);
				}
				CenterPiece(Widget);
			}
			Widget->InvalidateLayoutAndVolatility();
		}
		++State().Reloads;
		const double Ms = (FPlatformTime::Seconds() - Start) * 1000.0;
		// 저장 → 반영 시간은 cb.py 쪽에서 잰다(이 줄이 events.txt에 생기는 시각) — 파일 시각과 엔진 시계를 빼면 0.6초쯤 늘 더 크게 나와 믿지 않는다
		Note(FString::Printf(TEXT("relayout %s why=%s instances=%d placed=%d problems=%d apply_ms=%.1f n=%d"),
			*Class->GetName(), Why, Instances.Num(), Placed, Problems, Ms, State().Reloads));
	}

	FWatch* FindWatch(UClass* Class)
	{
		for (FWatch& Watch : State().Watches)
		{
			if (Watch.Class.Get() == Class)
			{
				return &Watch;
			}
		}
		return nullptr;
	}

	bool Tick(float);

	void EnsureTicking()
	{
		if (!State().bTicking)
		{
			State().bTicking = true;
			// 0.1초마다 파일 시각만 본다(stat 한 번) — 저장에서 반영까지 이 간격 + 한 프레임
			FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateStatic(&Tick), 0.1f);
		}
	}

	void Open(const FString& Name, bool bUseLive, bool bRaw)
	{
		UWorld* World = GameWorld();
		UClass* Class = FindWidgetClassByName(Name);
		if (!World || !Class)
		{
			Note(FString::Printf(TEXT("open %s FAIL %s"), *Name, !World ? TEXT("no world") : TEXT("no class")));
			return;
		}
		const FString LayoutPath = LayoutPathFor(Class);
		TArray<UUserWidget*> Existing = LiveInstances(Class, World);
		FWatch* Watch = FindWatch(Class);
		if (!Watch)
		{
			Watch = &State().Watches.AddDefaulted_GetRef();
			Watch->Class = Class;
		}
		Watch->LayoutPath = LayoutPath;
		Watch->Stamp = IFileManager::Get().GetTimeStamp(*LayoutPath);
		UUserWidget* Widget = (bUseLive && Existing.Num() > 0) ? Existing[0] : Watch->Opened.Get();
		if (!Widget)
		{
			APlayerController* PC = World->GetFirstPlayerController();
			Widget = PC ? CreateWidget<UUserWidget>(PC, Class) : CreateWidget<UUserWidget>(World, Class);
			if (!Widget)
			{
				Note(FString::Printf(TEXT("open %s FAIL create"), *Name));
				return;
			}
			Widget->AddToViewport(500);
			Watch->bOpenedHere = true;
			Watch->Opened = Widget;
			if (FForgeUILive::Hooks().FillPreview)
			{
				FForgeUILive::Hooks().FillPreview(Widget);
			}
			// 크기는 테마 글꼴이 입혀진 뒤에 재야 맞다(uiport가 겪은 21px 어긋남) — 다음 틱에 가운데로
			TWeakObjectPtr<UUserWidget> Weak = Widget;
			FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Weak](float)
			{
				CenterPiece(Weak.Get());
				return false;
			}), 0.2f);
		}
		if (Widget->GetVisibility() == ESlateVisibility::Collapsed || Widget->GetVisibility() == ESlateVisibility::Hidden)
		{
			Widget->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
		}
		EnsureTicking();
		// 열 때 한 번 명세를 입힌다 — WBP가 명세보다 옛것이면(굽기 전 고친 것) 처음부터 명세대로 보이게
		// `raw` = 명세를 안 입히고 WBP 그대로(구운 것과 미리보기를 견줄 때). 저장하면 그때부터 명세대로
		if (FPaths::FileExists(LayoutPath) && !bRaw)
		{
			Relayout(*Watch, TEXT("open"));
		}
		// `asset=`은 forge.py가 읽는다 — 에디터에서 그 WBP를 저장하면(.uasset 시각) 엔진을 다시 띄워 같은 창을 다시 연다
		Note(FString::Printf(TEXT("open %s ok live=%d asset=%s layout=%s"), *Class->GetName(), (bUseLive && Existing.Num() > 0) ? 1 : 0, *Class->GetPackage()->GetName(),
			FPaths::FileExists(LayoutPath) ? *LayoutPath : TEXT("(없음 — WBP 그대로, 저장해도 바뀌지 않는다)")));
	}

	void Close(const FString& Name)
	{
		for (int32 Index = State().Watches.Num() - 1; Index >= 0; --Index)
		{
			FWatch& Watch = State().Watches[Index];
			if (Name == TEXT("all") || (Watch.Class.IsValid() && Watch.Class->GetName().StartsWith(Name)))
			{
				if (UUserWidget* Widget = Watch.Opened.Get())
				{
					Widget->RemoveFromParent();
				}
				State().Watches.RemoveAt(Index);
			}
		}
		Note(FString::Printf(TEXT("close %s"), *Name));
	}

	void Shot(const FString& Name)
	{
		const FString Path = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("UILive") / (Name.IsEmpty() ? FString(TEXT("uilive")) : Name) + TEXT(".png"));
		IFileManager::Get().Delete(*Path, false, true, true);
		/**
		 * **해상도가 실제로 바뀐 뒤에 찍는다** — `r.SetRes`는 다음 프레임들에 걸쳐 먹어서, 같은 명령 묶음에서 바로 찍으면 2560×1600을 부탁한
		 * 사진이 1920×1080으로 나왔다(2026-11-17 첫 판). 바뀐 것을 보고 두 프레임쯤(배치 다시 재기) 더 기다린다. 3초 넘으면 그대로 찍고 `vp=`로 남긴다
		 */
		const double Start = FPlatformTime::Seconds();
		const FIntPoint Want = State().WantRes;
		TSharedRef<int32> Settled = MakeShared<int32>(0);
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Path, Start, Want, Settled](float)
		{
			FVector2D Vp = FVector2D::ZeroVector;
			if (GEngine && GEngine->GameViewport)
			{
				GEngine->GameViewport->GetViewportSize(Vp);
			}
			const bool bMatches = Want.X <= 0 || (FMath::RoundToInt(Vp.X) == Want.X && FMath::RoundToInt(Vp.Y) == Want.Y);
			if (bMatches && ++(*Settled) < 3 && FPlatformTime::Seconds() - Start < 3.0)
			{
				return true;
			}
			if (!bMatches && FPlatformTime::Seconds() - Start < 3.0)
			{
				return true;
			}
			FScreenshotRequest::RequestScreenshot(Path, true, false);
			Note(FString::Printf(TEXT("shot %s vp=%.0fx%.0f%s"), *Path, Vp.X, Vp.Y, bMatches ? TEXT("") : TEXT(" (해상도가 아직 안 바뀜)")));
			return false;
		}), 0.05f);
	}

	void RunCommand(const FString& Line)
	{
		TArray<FString> Args;
		Line.ParseIntoArrayWS(Args);
		if (Args.Num() == 0)
		{
			return;
		}
		const FString Verb = Args[0].ToLower();
		const FString Arg = Args.Num() > 1 ? Args[1] : FString();
		if (Verb == TEXT("open"))
		{
			Open(Arg, Args.Contains(TEXT("live")), Args.Contains(TEXT("raw")));
		}
		else if (Verb == TEXT("close"))
		{
			Close(Arg.IsEmpty() ? FString(TEXT("all")) : Arg);
		}
		else if (Verb == TEXT("reload"))
		{
			for (FWatch& Watch : State().Watches)
			{
				if (Arg.IsEmpty() || (Watch.Class.IsValid() && Watch.Class->GetName().StartsWith(Arg)))
				{
					Relayout(Watch, TEXT("command"));
				}
			}
		}
		else if (Verb == TEXT("shot"))
		{
			Shot(Arg);
		}
		else if (Verb == TEXT("res") && Arg.Contains(TEXT("x")))
		{
			// 판 안에서 해상도 — 창 없이 그려도 바뀐다
			GEngine->Exec(GameWorld(), *FString::Printf(TEXT("r.SetRes %sw"), *Arg));
			FString W, H;
			Arg.Split(TEXT("x"), &W, &H);
			State().WantRes = FIntPoint(FCString::Atoi(*W), FCString::Atoi(*H));
			Note(FString::Printf(TEXT("res %s"), *Arg));
		}
		else if (Verb == TEXT("list"))
		{
			for (const FWatch& Watch : State().Watches)
			{
				Note(FString::Printf(TEXT("watch %s layout=%s opened_here=%d"), Watch.Class.IsValid() ? *Watch.Class->GetName() : TEXT("?"), *Watch.LayoutPath, Watch.bOpenedHere ? 1 : 0));
			}
		}
		else
		{
			// 그 밖은 콘솔 명령 그대로
			GEngine->Exec(GameWorld(), *Line);
			Note(FString::Printf(TEXT("exec %s"), *Line));
		}
	}

	void PollCommands()
	{
		FState& S = State();
		if (S.Dir.IsEmpty())
		{
			return;
		}
		UWorld* World = GameWorld();
		const bool bReady = World && World->HasBegunPlay() && World->GetFirstPlayerController();
		if (bReady && !S.bReadyWritten)
		{
			S.bReadyWritten = true;
			WriteFile(TEXT("state.txt"), FString::Printf(TEXT("%u ready %s"), FPlatformProcess::GetCurrentProcessId(), *World->GetMapName()));
			Note(FString::Printf(TEXT("ready map=%s"), *World->GetMapName()));
		}
		if (!bReady)
		{
			return;
		}
		// cb.py는 `cmd.tmp`에 다 쓴 뒤 이름을 바꾼다 — 반쯤 쓴 것을 안 읽게
		const FString CmdPath = S.Dir / TEXT("cmd.txt");
		if (!FPaths::FileExists(CmdPath))
		{
			return;
		}
		FString Text;
		FFileHelper::LoadFileToString(Text, *CmdPath);
		IFileManager::Get().Delete(*CmdPath, false, true, true);
		TArray<FString> Lines;
		Text.ParseIntoArrayLines(Lines, true);
		FString Id;
		for (const FString& Line : Lines)
		{
			if (Line.StartsWith(TEXT("id=")))
			{
				Id = Line.RightChop(3);
				continue;
			}
			RunCommand(Line.TrimStartAndEnd());
		}
		if (!Id.IsEmpty())
		{
			WriteFile(FString::Printf(TEXT("ack_%s.txt"), *Id), TEXT("done"));
		}
	}

	bool Tick(float)
	{
		PollCommands();
		for (FWatch& Watch : State().Watches)
		{
			const FDateTime Stamp = IFileManager::Get().GetTimeStamp(*Watch.LayoutPath);
			if (Stamp != FDateTime::MinValue() && Stamp != Watch.Stamp)
			{
				Watch.Stamp = Stamp;
				Relayout(Watch, TEXT("save"));
			}
		}
		return true;
	}

	void StartDir(const FString& Dir)
	{
		State().Dir = FPaths::ConvertRelativePathToFull(Dir);
		State().bReadyWritten = false;
		IFileManager::Get().MakeDirectory(*State().Dir, true);
		WriteFile(TEXT("state.txt"), FString::Printf(TEXT("%u starting"), FPlatformProcess::GetCurrentProcessId()));
		EnsureTicking();
	}
}

// ================================================================ 밖에 여는 것

FForgeUILiveHooks& FForgeUILive::Hooks()
{
	static FForgeUILiveHooks Instance;
	return Instance;
}

void FForgeUILive::RunCommand(const FString& Line)
{
	ForgeUILiveImpl::RunCommand(Line);
}

void FForgeUILive::StartCommandDir(const FString& Dir)
{
	ForgeUILiveImpl::StartDir(Dir);
}

int32 FForgeUILive::ApplyLayoutText(UUserWidget* Widget, const FString& LayoutText, TArray<FString>& OutProblems)
{
	ForgeUILiveImpl::FApplyResult Result = ForgeUILiveImpl::ApplyLayout(Widget, LayoutText);
	OutProblems.Append(Result.Problems);
	return Result.Placed;
}

class FForgeUILiveModule : public IModuleInterface
{
public:
	virtual void StartupModule() override
	{
		Command = IConsoleManager::Get().RegisterConsoleCommand(
			TEXT("Forge.UILive"),
			TEXT("Forge.UILive open <WBP> [live] [raw] | close [WBP|all] | reload [WBP] | shot [name] | res <W>x<H> | list | <any console command> — "
			     "save Config/UI/<C++ parent>.layout and the live widget is rebuilt in place (the WBP asset is not touched; bake with forge.py uibake). "
			     "live = the instance the game already shows"),
			FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
			{
				FForgeUILive::RunCommand(FString::Join(Args, TEXT(" ")));
			}));
		// `-ForgeUILive=<폴더>` — 엔진이 다 뜬 뒤(월드 · 뷰포트가 생긴 뒤) 명령 파일을 보기 시작한다
		PostInit = FCoreDelegates::OnPostEngineInit.AddLambda([]()
		{
			FString Dir;
			if (FParse::Value(FCommandLine::Get(), TEXT("-ForgeUILive="), Dir))
			{
				FForgeUILive::StartCommandDir(Dir);
			}
		});
	}

	virtual void ShutdownModule() override
	{
		FCoreDelegates::OnPostEngineInit.Remove(PostInit);
		if (Command)
		{
			IConsoleManager::Get().UnregisterConsoleObject(Command);
			Command = nullptr;
		}
	}

private:
	IConsoleObject* Command = nullptr;
	FDelegateHandle PostInit;
};

IMPLEMENT_MODULE(FForgeUILiveModule, ForgeUILive)
