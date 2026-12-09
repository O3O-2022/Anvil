#include "WidgetBuilderEditorPrivate.h"

#define LOCTEXT_NAMESPACE "WidgetBuilder"

namespace WB
{

	/** 만든 · 고친 위젯 블루프린트를 컴파일하고, 줄 클래스 · 프로젝트 설정을 잇고, 저장한다. */
	void LinkAndSave(const TMap<UClass*, UWidgetBlueprint*>& Made, const TCHAR* Title)
	{
		for (const TPair<UClass*, UWidgetBlueprint*>& Pair : Made)
		{
			FKismetEditorUtilities::CompileBlueprint(Pair.Value);
		}

		auto Candidate = [&Made](UClass* Base) -> UClass*
		{
			UClass* Child = nullptr;
			for (const TPair<UClass*, UWidgetBlueprint*>& Pair : Made)
			{
				if (!Pair.Value->GeneratedClass || !Pair.Key->IsChildOf(Base))
				{
					continue;
				}
				if (Pair.Key == Base)
				{
					return Pair.Value->GeneratedClass;
				}
				Child = Child ? Child : Pair.Value->GeneratedClass.Get();
			}
			return Child;
		};

		// 줄 · 조각 클래스(Class Defaults의 TSubclassOf)가 비었거나 C++ 추상 부모면 만든 WBP로.
		int32 Linked = 0;
		for (const TPair<UClass*, UWidgetBlueprint*>& Pair : Made)
		{
			UObject* Defaults = Pair.Value->GeneratedClass ? Pair.Value->GeneratedClass->GetDefaultObject() : nullptr;
			if (!Defaults)
			{
				continue;
			}
			bool bChanged = false;
			for (TFieldIterator<FClassProperty> It(Pair.Value->GeneratedClass); It; ++It)
			{
				if (!It->HasAnyPropertyFlags(CPF_Edit))
				{
					continue;
				}
				const UClass* Value = Cast<UClass>(It->GetObjectPropertyValue_InContainer(Defaults));
				if (Value && !Value->HasAnyClassFlags(CLASS_Abstract) && IsValid(Value))
				{
					continue;
				}
				if (UClass* Pick = Candidate(It->MetaClass))
				{
					Defaults->Modify();
					It->SetObjectPropertyValue_InContainer(Defaults, Pick);
					bChanged = true;
					++Linked;
					Say(FString::Printf(TEXT("  %s.%s = %s"), *Pair.Value->GetName(), *It->GetName(), *Pick->GetName()));
				}
			}
			if (bChanged)
			{
				Touch(Pair.Value, false);
			}
		}

		/**
		 * **화면 안에 박아 넣은 조각도 고친다.**
		 *
		 * `WBFill`로 넣은 조각(인벤토리 · 교전 띠 …)은 넣던 **그 순간의 클래스 기본값을 복사해서** 트리에
		 * 저장된다. 그래서 위에서 기본값을 이어 줘도 이미 박혀 있는 조각은 빈 값을 그대로 물고 있다 —
		 * `WB.AutoAll`을 몇 번 돌려도 화면에 `줄 클래스가 비어 있다`가 사라지지 않던 이유가 이것이다.
		 */
		int32 Embedded = 0;
		for (const TPair<UClass*, UWidgetBlueprint*>& Pair : Made)
		{
			UWidgetTree* Tree = Pair.Value->WidgetTree;
			if (!Tree)
			{
				continue;
			}
			TArray<UWidget*> All;
			Tree->GetAllWidgets(All);
			bool bChanged = false;
			for (UWidget* Widget : All)
			{
				UUserWidget* Child = Cast<UUserWidget>(Widget);
				UObject* ChildDefaults = Child ? Child->GetClass()->GetDefaultObject() : nullptr;
				if (!ChildDefaults)
				{
					continue;
				}
				for (TFieldIterator<FClassProperty> It(Child->GetClass()); It; ++It)
				{
					if (!It->HasAnyPropertyFlags(CPF_Edit))
					{
						continue;
					}
					const UClass* Value = Cast<UClass>(It->GetObjectPropertyValue_InContainer(Child));
					if (Value && !Value->HasAnyClassFlags(CLASS_Abstract) && IsValid(Value))
					{
						continue;
					}
					UClass* FromDefault = Cast<UClass>(It->GetObjectPropertyValue_InContainer(ChildDefaults));
					if (!FromDefault || FromDefault->HasAnyClassFlags(CLASS_Abstract))
					{
						continue;
					}
					Child->Modify();
					It->SetObjectPropertyValue_InContainer(Child, FromDefault);
					bChanged = true;
					++Embedded;
					Say(FString::Printf(TEXT("  %s 안의 %s.%s = %s"), *Pair.Value->GetName(), *Child->GetName(),
					                    *It->GetName(), *FromDefault->GetName()));
				}
			}
			if (bChanged)
			{
				Touch(Pair.Value, false);
			}
		}
		Linked += Embedded;

		// 프로젝트 설정(Developer Settings)의 위젯 칸 중 비어 있고, MetaClass가 만든 WBP의 부모와 정확히 같은 것.
		int32 SettingsLinked = 0;
		for (TObjectIterator<UClass> It; It; ++It)
		{
			if (!It->IsChildOf(UDeveloperSettings::StaticClass()) || It->HasAnyClassFlags(CLASS_Abstract))
			{
				continue;
			}
			UObject* Settings = It->GetDefaultObject();
			bool bChanged = false;
			for (TFieldIterator<FStructProperty> PropIt(*It); PropIt; ++PropIt)
			{
				if (PropIt->Struct != TBaseStructure<FSoftClassPath>::Get() || !PropIt->HasMetaData(TEXT("MetaClass")))
				{
					continue;
				}
				FSoftClassPath* Path = PropIt->ContainerPtrToValuePtr<FSoftClassPath>(Settings);
				// 비었거나, 가리키던 에셋이 사라졌으면(폴더를 옮기거나 지운 뒤) 다시 잇는다. 살아 있는 값은 그대로 둔다.
				if (!Path->IsNull() && Path->TryLoadClass<UUserWidget>() != nullptr)
				{
					continue;
				}
				const UClass* Meta = FindObject<UClass>(nullptr, *PropIt->GetMetaData(TEXT("MetaClass")));
				UWidgetBlueprint* const* Exact = Meta ? Made.Find(const_cast<UClass*>(Meta)) : nullptr;
				if (Exact && (*Exact)->GeneratedClass)
				{
					*Path = FSoftClassPath((*Exact)->GeneratedClass);
					bChanged = true;
					++SettingsLinked;
					Say(FString::Printf(TEXT("  설정 %s.%s = %s"), *It->GetName(), *PropIt->GetName(), *(*Exact)->GetName()));
				}
			}
			if (bChanged)
			{
				Settings->TryUpdateDefaultConfigFile();
			}
		}

		TArray<UPackage*> Packages;
		for (const TPair<UClass*, UWidgetBlueprint*>& Pair : Made)
		{
			Packages.Add(Pair.Value->GetOutermost());
		}
		UEditorLoadingAndSavingUtils::SavePackages(Packages, true);
		Say(FString::Printf(TEXT("==== %s 끝: 위젯 블루프린트 %d개 · 줄/조각 연결 %d · 프로젝트 설정 %d. 모양은 자리 표시용이다 — 디자이너에서 다듬을 것."),
		                    Title, Made.Num(), Linked, SettingsLinked));
	}

	/** 접두어로 시작하는 C++ 위젯 부모 전부를 위젯 블루프린트로 만들고, 줄 클래스 · 프로젝트 설정까지 잇는다. */
	void AutoAll(const FString& Prefix, const FString& Folder)
	{
		TArray<UClass*> Parents;
		for (TObjectIterator<UClass> It; It; ++It)
		{
			UClass* Class = *It;
			if (Class->HasAnyClassFlags(CLASS_Native) && Class->IsChildOf(UUserWidget::StaticClass()) && Class->GetName().StartsWith(Prefix)
				&& !Class->HasAnyClassFlags(CLASS_Deprecated | CLASS_NewerVersionExists) && BindProperties(Class).Num() > 0)
			{
				Parents.Add(Class);
			}
		}
		Parents.Sort([](const UClass& A, const UClass& B) { return A.GetName() < B.GetName(); });

		TMap<UClass*, UWidgetBlueprint*> Made;
		for (UClass* Parent : Parents)
		{
			// 이미 그 부모로 만든 위젯 블루프린트가 있으면 그것을 쓴다(폴더가 달라도).
			if (UClass* Existing = FindWidgetBlueprintClassFor(Parent); Existing && Existing->ClassGeneratedBy)
			{
				if (UWidgetBlueprint* Blueprint = Cast<UWidgetBlueprint>(Existing->ClassGeneratedBy))
				{
					if (Blueprint->ParentClass == Parent)
					{
						Made.Add(Parent, Blueprint);
						continue;
					}
				}
			}
			FString Name = Parent->GetName();
			Name.RemoveFromStart(Prefix);
			Name.RemoveFromEnd(TEXT("Widget"));
			if (UWidgetBlueprint* Blueprint = Create(TEXT("WBP_") + Name, Parent, Folder))
			{
				Made.Add(Parent, Blueprint);
			}
		}
		/**
		 * **명세가 있으면 명세대로 짠다.**
		 *
		 * 예전에는 이 명령이 힌트로만 짰다. 그래서 `Config/UI/*.layout`을 아무리 고쳐 놓아도
		 * `WB.AutoAll`만 돌린 사람 눈에는 **화면이 하나도 안 바뀌었다** — 배치를 바꾸려면 다른 명령을
		 * 하나 더 알아야 한다는 것을, 화면 어디에도 안 적혀 있는 채로.
		 */
		TArray<FString> Problems;
		TSet<UWidgetBlueprint*> FromSpecSet;
		for (const TPair<UClass*, UWidgetBlueprint*>& Pair : Made)
		{
			const FString File = FindLayoutFile(Pair.Key);
			if (!File.IsEmpty() && ApplyLayoutFile(Pair.Value, File, Problems) >= 0)
			{
				FromSpecSet.Add(Pair.Value);
			}
		}
		// 두 번 짠다. 첫 번째에서 못 넣은 조각(다른 WBP를 담는 자리)이 두 번째에 들어간다.
		for (int32 Pass = 0; Pass < 2; ++Pass)
		{
			for (const TPair<UClass*, UWidgetBlueprint*>& Pair : Made)
			{
				Scaffold(Pair.Value, Pass == 0, FromSpecSet.Contains(Pair.Value));
			}
		}
		for (const FString& Problem : Problems)
		{
			Warn(TEXT("  ") + Problem);
		}
		Say(FString::Printf(TEXT("명세 %d개 · 힌트 %d개"), FromSpecSet.Num(), Made.Num() - FromSpecSet.Num()));
		LinkAndSave(Made, TEXT("자동 제작"));
	}

	/**
	 * **C++을 고친 뒤 한 번.** 이미 있는 위젯 블루프린트를 훑어 부모가 새로 받게 된 위젯을 넣고, 종류가 바뀐 위젯을 바꿔 끼우고,
	 * 줄 클래스 · 프로젝트 설정을 다시 잇고 저장한다. 디자이너에서 손댄 배치 · 모양은 건드리지 않는다.
	 */
	void AutoUpdateAll(const FString& Prefix)
	{
		TMap<UClass*, UWidgetBlueprint*> Found;
		CollectGenerated(Prefix, Found);
		TMap<UClass*, UWidgetBlueprint*> Made;
		int32 Retyped = 0;
		TArray<FString> Unused;

		for (const TPair<UClass*, UWidgetBlueprint*>& Pair : Found)
		{
			UClass* Parent = Pair.Key;
			UWidgetBlueprint* Blueprint = Pair.Value;
			const TArray<FObjectProperty*> Binds = BindProperties(Parent);

			// 이름은 같은데 종류가 달라진 위젯은 바꿔 끼운다(안 그러면 컴파일이 막힌다).
			for (FObjectProperty* Prop : Binds)
			{
				UWidget* Widget = Blueprint->WidgetTree->FindWidget(Prop->GetFName());
				if (Widget && !Widget->IsA(Prop->PropertyClass))
				{
					const FScopedTransaction Transaction(LOCTEXT("Retype", "Widget Builder: Retype"));
					Blueprint->Modify();
					Blueprint->WidgetTree->Modify();
					Say(FString::Printf(TEXT("%s: '%s' 종류가 %s → %s로 바뀌어 다시 만든다"), *Blueprint->GetName(), *Prop->GetName(),
					                    *Widget->GetClass()->GetName(), *Prop->PropertyClass->GetName()));
					Discard(Blueprint->WidgetTree, Widget);
					++Retyped;
				}
			}

			// 부모가 더 이상 받지 않는(C++에서 지운) 이름은 알려만 준다 — 디자이너가 쓰고 있을 수 있다.
			TSet<FName> BindNames;
			for (const FObjectProperty* Prop : Binds)
			{
				BindNames.Add(Prop->GetFName());
			}
			TArray<UWidget*> All;
			Blueprint->WidgetTree->GetAllWidgets(All);
			for (const UWidget* Widget : All)
			{
				if (Widget->bIsVariable && Widget->GetName().StartsWith(TEXT("Auto_")) == false && !BindNames.Contains(Widget->GetFName())
					&& FindFProperty<FProperty>(Parent, Widget->GetFName()) != nullptr)
				{
					Unused.Add(FString::Printf(TEXT("%s.%s"), *Blueprint->GetName(), *Widget->GetName()));
				}
			}
			Made.Add(Parent, Blueprint);
		}

		if (Made.Num() == 0)
		{
			Warn(FString::Printf(TEXT("'%s'로 시작하는 C++ 부모의 위젯 블루프린트가 없다 — 먼저 `WB.AutoAll`."), *Prefix));
			return;
		}
		for (int32 Pass = 0; Pass < 2; ++Pass)
		{
			for (const TPair<UClass*, UWidgetBlueprint*>& Pair : Made)
			{
				// 명세가 있는 창은 명세가 배치의 주인이다 — 자동 틀을 짓지 않는다(`Scaffold`의 bSpecLaidOut).
				Scaffold(Pair.Value, Pass == 0, !FindLayoutFile(Pair.Key).IsEmpty());
			}
		}
		if (Retyped > 0)
		{
			Say(FString::Printf(TEXT("종류가 바뀐 위젯 %d개를 다시 만들었다."), Retyped));
		}
		for (const FString& Each : Unused)
		{
			Say(FString::Printf(TEXT("  더 이상 쓰이지 않는 이름: %s (지우려면 WB.Use + WB.Remove)"), *Each));
		}
		LinkAndSave(Made, TEXT("자동 업데이트"));
	}

	/** 위젯 하나를 글로. 트리 · 칸 값 · 빠진 바인드 · 클래스 칸. */
	void DumpOne(UWidgetBlueprint* Blueprint, UClass* Parent, FString& Out)
	{
		Out += FString::Printf(TEXT("\n==== %s  (부모 %s)\n"), *Blueprint->GetName(),
		                       Parent ? *Parent->GetName() : TEXT("?"));

		// 트리. 칸(슬롯) 값까지 적는다 — 안 보이는 원인의 대부분이 칸에 있다.
		TFunction<void(UWidget*, int32)> Walk = [&](UWidget* Widget, int32 Depth)
		{
			if (!Widget)
			{
				return;
			}
			FString Slot;
			if (const UCanvasPanelSlot* AsCanvas = Cast<UCanvasPanelSlot>(Widget->Slot))
			{
				const FAnchors A = AsCanvas->GetAnchors();
				const FMargin O = AsCanvas->GetOffsets();
				Slot = FString::Printf(TEXT("  캔버스 앵커(%.2f,%.2f~%.2f,%.2f) 여백(%.0f,%.0f,%.0f,%.0f) 정렬(%.2f,%.2f)%s"),
				                       A.Minimum.X, A.Minimum.Y, A.Maximum.X, A.Maximum.Y, O.Left, O.Top, O.Right, O.Bottom,
				                       AsCanvas->GetAlignment().X, AsCanvas->GetAlignment().Y,
				                       AsCanvas->GetAutoSize() ? TEXT(" 자동크기") : TEXT(""));
			}
			else if (const UVerticalBoxSlot* AsVertical = Cast<UVerticalBoxSlot>(Widget->Slot))
			{
				const FMargin Pad = AsVertical->GetPadding();
				Slot = FString::Printf(TEXT("  세로칸 여백(%.0f,%.0f,%.0f,%.0f) %s"), Pad.Left, Pad.Top, Pad.Right, Pad.Bottom,
				                       AsVertical->GetSize().SizeRule == ESlateSizeRule::Fill ? TEXT("채움") : TEXT("자동"));
			}
			else if (const UHorizontalBoxSlot* AsHorizontal = Cast<UHorizontalBoxSlot>(Widget->Slot))
			{
				const FMargin Pad = AsHorizontal->GetPadding();
				Slot = FString::Printf(TEXT("  가로칸 여백(%.0f,%.0f,%.0f,%.0f) %s"), Pad.Left, Pad.Top, Pad.Right, Pad.Bottom,
				                       AsHorizontal->GetSize().SizeRule == ESlateSizeRule::Fill ? TEXT("채움") : TEXT("자동"));
			}
			FString Extra;
			if (const USizeBox* AsSize = Cast<USizeBox>(Widget))
			{
				// 안 정한 쪽은 0으로 나온다 — 어느 축을 못 박았는지는 그것으로 구별된다.
				Extra = FString::Printf(TEXT("  크기지정(w%.0f h%.0f)"), AsSize->GetWidthOverride(), AsSize->GetHeightOverride());
			}
			else if (const UTextBlock* AsText = Cast<UTextBlock>(Widget))
			{
				Extra = FString::Printf(TEXT("  글자 \"%s\""), *AsText->GetText().ToString().Left(28));
			}
			else if (const UImage* AsImage = Cast<UImage>(Widget))
			{
				Extra = AsImage->GetBrush().GetResourceObject() ? TEXT("  그림 있음") : TEXT("  **그림 비었음**");
			}
			Out += FString::Printf(TEXT("%s%s [%s]%s%s%s\n"), *FString::ChrN(Depth * 2, TEXT(' ')), *Widget->GetName(),
			                       *Widget->GetClass()->GetName(), Widget->bIsVariable ? TEXT(" ★") : TEXT(""),
			                       *Slot, *Extra);
			if (const UPanelWidget* Panel = Cast<UPanelWidget>(Widget))
			{
				for (int32 Index = 0; Index < Panel->GetChildrenCount(); ++Index)
				{
					Walk(const_cast<UPanelWidget*>(Panel)->GetChildAt(Index), Depth + 1);
				}
			}
		};
		Walk(Blueprint->WidgetTree ? Blueprint->WidgetTree->RootWidget : nullptr, 1);

		// C++이 받기로 한 이름 중 빠진 것.
		TArray<FString> Missing;
		TArray<FString> Wrong;
		for (const FObjectProperty* Prop : BindProperties(Parent))
		{
			UWidget* Widget = Blueprint->WidgetTree ? Blueprint->WidgetTree->FindWidget(Prop->GetFName()) : nullptr;
			if (!Widget)
			{
				Missing.Add(Prop->GetName());
			}
			else if (!Widget->IsA(Prop->PropertyClass))
			{
				Wrong.Add(FString::Printf(TEXT("%s(%s≠%s)"), *Prop->GetName(), *Widget->GetClass()->GetName(), *Prop->PropertyClass->GetName()));
			}
		}
		if (Missing.Num() > 0)
		{
			Out += FString::Printf(TEXT("  빠진 바인드: %s\n"), *FString::Join(Missing, TEXT(", ")));
		}
		if (Wrong.Num() > 0)
		{
			Out += FString::Printf(TEXT("  종류 틀림: %s\n"), *FString::Join(Wrong, TEXT(", ")));
		}

		// 줄 · 조각 클래스 칸. 여기가 비면 목록이 통째로 빈다.
		if (UObject* Defaults = Blueprint->GeneratedClass ? Blueprint->GeneratedClass->GetDefaultObject() : nullptr)
		{
			for (TFieldIterator<FClassProperty> It(Blueprint->GeneratedClass); It; ++It)
			{
				if (!It->HasAnyPropertyFlags(CPF_Edit))
				{
					continue;
				}
				const UClass* Value = Cast<UClass>(It->GetObjectPropertyValue_InContainer(Defaults));
				Out += FString::Printf(TEXT("  %s = %s\n"), *It->GetName(), Value ? *Value->GetName() : TEXT("**비었음**"));
			}
		}
	}

	/** 만들어 둔 위젯 전부를 글로 떨군다. */
	void Dump(const FString& Prefix)
	{
		TMap<UClass*, UWidgetBlueprint*> Found;
		CollectGenerated(Prefix, Found);
		if (Found.Num() == 0)
		{
			Warn(FString::Printf(TEXT("'%s'로 시작하는 위젯 블루프린트가 없다."), *Prefix));
			return;
		}
		FString Out = FString::Printf(TEXT("# 위젯 블루프린트 %d개 — ★ = C++이 받는 이름\n"), Found.Num());
		for (const TPair<UClass*, UWidgetBlueprint*>& Pair : Found)
		{
			DumpOne(Pair.Value, Pair.Key, Out);
		}
		const FString Path = FPaths::ProjectSavedDir() / TEXT("WidgetDump.txt");
		FFileHelper::SaveStringToFile(Out, *Path, FFileHelper::EEncodingOptions::ForceUTF8);
		Say(FString::Printf(TEXT("==== %d개 → %s"), Found.Num(), *Path));
	}

	void RelayoutAll(const FString& Prefix)
	{
		TMap<UClass*, UWidgetBlueprint*> Made;
		CollectGenerated(Prefix, Made);
		if (Made.Num() == 0)
		{
			Warn(FString::Printf(TEXT("'%s'로 시작하는 C++ 부모의 위젯 블루프린트가 없다 — 먼저 `WB.AutoAll`."), *Prefix));
			return;
		}
		// **명세가 있으면 명세가 이긴다.**
		//
		// 예전에는 힌트로 짜는 이 명령과 명세대로 짜는 `WB.LayoutAll`이 따로 있었다. 둘이 따로 있으면
		// 반드시 틀린 쪽을 부른다 — 명세를 고쳐 놓고 이쪽을 돌리면 아무것도 안 바뀌고, 순서를 거꾸로
		// 하면 애써 쓴 명세가 힌트 배치로 덮인다. 이제 부르는 쪽은 하나만 알면 된다.
		TArray<FString> Problems;
		TSet<UWidgetBlueprint*> FromSpecSet;
		for (const TPair<UClass*, UWidgetBlueprint*>& Pair : Made)
		{
			const FString File = FindLayoutFile(Pair.Key);
			if (!File.IsEmpty() && ApplyLayoutFile(Pair.Value, File, Problems) >= 0)
			{
				FromSpecSet.Add(Pair.Value);
				Say(FString::Printf(TEXT("%s ← %s"), *Pair.Value->GetName(), *FPaths::GetCleanFilename(File)));
				continue;
			}
			Relayout(Pair.Value, true);
		}
		// 새로 생긴 위젯 · 조각은 여기서 채워진다(두 번 — 조각이 다른 WBP를 담을 수 있다).
		for (int32 Pass = 0; Pass < 2; ++Pass)
		{
			for (const TPair<UClass*, UWidgetBlueprint*>& Pair : Made)
			{
				Scaffold(Pair.Value, true, FromSpecSet.Contains(Pair.Value));
			}
		}
		const int32 FromSpec = FromSpecSet.Num();
		for (const FString& Problem : Problems)
		{
			Warn(TEXT("  ") + Problem);
		}
		Say(FString::Printf(TEXT("명세 %d개 · 힌트 %d개"), FromSpec, Made.Num() - FromSpec));
		LinkAndSave(Made, TEXT("배치 다시 짜기"));
	}

	/** 테마를 바꾸고 이미 만들어 둔 위젯 전부에 다시 입힌다. */
	void ApplyTheme(const FString& ThemeName, const FString& Prefix)
	{
		if (!ThemeName.IsEmpty())
		{
			FWBTheme Wanted;
			if (!BuiltInTheme(ThemeName, Wanted))
			{
				Warn(FString::Printf(TEXT("'%s' 테마가 없다 — Tactical · Field · SciFiDark · ModernLight 중에서."), *ThemeName));
				return;
			}
			GTheme = Wanted;
			SaveThemeChoice();
		}
		TMap<UClass*, UWidgetBlueprint*> Made;
		CollectGenerated(Prefix, Made);
		if (Made.Num() == 0)
		{
			Say(FString::Printf(TEXT("테마: %s (아직 만든 위젯이 없다 — `WB.AutoAll` 뒤에 다시)"), *GTheme.Name));
			return;
		}
		int32 Total = 0;
		for (const TPair<UClass*, UWidgetBlueprint*>& Pair : Made)
		{
			Total += Restyle(Pair.Value);
		}
		Say(FString::Printf(TEXT("테마 '%s' — 위젯 블루프린트 %d개 · 조각 %d개에 다시 입혔다."), *GTheme.Name, Made.Num(), Total));
		LinkAndSave(Made, TEXT("테마 적용"));
	}

	UPanelWidget* ParentPanelFor(UWidgetBlueprint* Blueprint, const FString& ParentName)
	{
		if (ParentName.IsEmpty())
		{
			return DefaultHost(Blueprint);
		}
		UPanelWidget* Panel = Cast<UPanelWidget>(Blueprint->WidgetTree->FindWidget(FName(*ParentName)));
		if (!Panel)
		{
			Warn(FString::Printf(TEXT("'%s'는 없거나 패널이 아니다."), *ParentName));
		}
		return Panel;
	}

	// ------------------------------------------------------------------ 콘솔

	/** 아래 모듈 쪽에서 정의한다. 창을 띄우는 일은 슬레이트 쪽 코드라 여기서는 이름만 안다. */
	void OpenBuilderWindow();
}

#undef LOCTEXT_NAMESPACE
