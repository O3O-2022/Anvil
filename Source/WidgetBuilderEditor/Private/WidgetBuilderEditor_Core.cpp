#include "WidgetBuilderEditorPrivate.h"

#define LOCTEXT_NAMESPACE "WidgetBuilder"

namespace WB
{
	/** `WB.Use`로 고른 대상. 없으면 마지막으로 연 위젯 블루프린트 편집기. */
	TWeakObjectPtr<UWidgetBlueprint> GCurrent;

	/** 새 위젯 블루프린트 폴더 — 프로젝트 설정 ▸ Widget Builder(예전에는 `/Game/HUD`가 박혀 있었다). */
	FString DefaultFolder()
	{
		return GetDefault<UWidgetBuilderSettings>()->DefaultFolder;
	}

	void Say(const FString& Message)
	{
		UE_LOG(LogWidgetBuilder, Display, TEXT("%s"), *Message);
		// 창이 열려 있으면 같은 말을 그 로그 칸에도 보낸다. 출력 로그를 따로 열어 두지 않아도 되게.
		WBApi::OnLog().Broadcast(Message, false);
	}

	void Warn(const FString& Message)
	{
		UE_LOG(LogWidgetBuilder, Warning, TEXT("%s"), *Message);
		WBApi::OnLog().Broadcast(Message, true);
	}

	/**
	 * 명령 인자 → 설정의 기본 접두어. **둘 다 비면 아무 클래스와도 안 맞는 글자를 돌려준다** — 빈 접두어는 `StartsWith`가 모든
	 * 위젯(엔진 · 플러그인 것까지)에 참이라, 그대로 두면 `WB.AutoAll`이 엔진 위젯마다 블루프린트를 만든다.
	 */
	FString ResolvePrefix(const FString& Arg)
	{
		const FString Prefix = UWidgetBuilderSettings::ResolvePrefix(Arg);
		if (Prefix.IsEmpty())
		{
			Warn(TEXT("접두어가 없다 — 명령에 주거나(WB.AutoAll XY) 프로젝트 설정 ▸ 플러그인 ▸ Widget Builder ▸ Default Prefix를 채운다."));
			return TEXT("<unset>");
		}
		return Prefix;
	}

	/** 콘솔이 공백으로 자른 인자를 다시 붙여 따옴표를 살린다(`"체력 100"`을 한 값으로). */
	TArray<FString> Tokenize(const TArray<FString>& Args)
	{
		const FString Line = FString::Join(Args, TEXT(" "));
		TArray<FString> Out;
		FString Token;
		bool bQuoted = false;
		for (const TCHAR Char : Line)
		{
			if (Char == TEXT('"'))
			{
				bQuoted = !bQuoted;
				continue;
			}
			if (!bQuoted && FChar::IsWhitespace(Char))
			{
				if (!Token.IsEmpty())
				{
					Out.Add(Token);
					Token.Reset();
				}
				continue;
			}
			Token.AppendChar(Char);
		}
		if (!Token.IsEmpty())
		{
			Out.Add(Token);
		}
		return Out;
	}

	FString JoinFrom(const TArray<FString>& Tokens, int32 Start)
	{
		TArray<FString> Rest;
		for (int32 Index = Start; Index < Tokens.Num(); ++Index)
		{
			Rest.Add(Tokens[Index]);
		}
		return FString::Join(Rest, TEXT(" "));
	}

	IAssetRegistry& Registry()
	{
		return FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
	}

	UWidgetBlueprint* FindWidgetBlueprint(const FString& NameOrPath)
	{
		if (NameOrPath.IsEmpty())
		{
			return nullptr;
		}
		if (NameOrPath.StartsWith(TEXT("/")))
		{
			FString ObjectPath = NameOrPath;
			if (!ObjectPath.Contains(TEXT(".")))
			{
				ObjectPath += TEXT(".") + FPackageName::GetShortName(NameOrPath);
			}
			return LoadObject<UWidgetBlueprint>(nullptr, *ObjectPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
		}
		TArray<FAssetData> Assets;
		Registry().GetAssetsByClass(UWidgetBlueprint::StaticClass()->GetClassPathName(), Assets, true);
		for (const FAssetData& Asset : Assets)
		{
			if (Asset.AssetName.ToString().Equals(NameOrPath, ESearchCase::IgnoreCase))
			{
				return Cast<UWidgetBlueprint>(Asset.GetAsset());
			}
		}
		return nullptr;
	}

	UWidgetBlueprint* Current(bool bWarn)
	{
		if (GCurrent.IsValid())
		{
			return GCurrent.Get();
		}
		if (GEditor)
		{
			const TArray<UObject*> Edited = GEditor->GetEditorSubsystem<UAssetEditorSubsystem>()->GetAllEditedAssets();
			for (int32 Index = Edited.Num() - 1; Index >= 0; --Index)
			{
				if (UWidgetBlueprint* Blueprint = Cast<UWidgetBlueprint>(Edited[Index]))
				{
					return Blueprint;
				}
			}
		}
		if (bWarn)
		{
			Warn(TEXT("대상 위젯 블루프린트가 없다 — `WB.Use 이름`으로 고르거나 위젯 블루프린트를 열어 둘 것."));
		}
		return nullptr;
	}

	/** 네이티브 짧은 이름(`TextBlock` · `CBHealthWidget`) · `/Script/…` 경로 · 위젯 블루프린트 이름(`WBP_ListEntry`). */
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
			if (const UWidgetBlueprint* Blueprint = FindWidgetBlueprint(In))
			{
				Found = Blueprint->GeneratedClass;
			}
		}
		return (Found && (!Base || Found->IsChildOf(Base))) ? Found : nullptr;
	}

	/** 이 클래스를 부모로 한 위젯 블루프린트의 클래스(부모가 같으면 우선). */
	UClass* FindWidgetBlueprintClassFor(UClass* Base)
	{
		TArray<FAssetData> Assets;
		Registry().GetAssetsByClass(UWidgetBlueprint::StaticClass()->GetClassPathName(), Assets, true);
		UClass* ChildMatch = nullptr;
		for (const FAssetData& Asset : Assets)
		{
			FString Tag;
			if (!Asset.GetTagValue(FName(TEXT("ParentClass")), Tag))
			{
				continue;
			}
			const FString ParentPath = FPackageName::ExportTextPathToObjectPath(Tag);
			const UClass* Parent = FindObject<UClass>(nullptr, *ParentPath);
			if (!Parent || !Parent->IsChildOf(Base))
			{
				continue;
			}
			const UWidgetBlueprint* Blueprint = Cast<UWidgetBlueprint>(Asset.GetAsset());
			if (!Blueprint || !Blueprint->GeneratedClass)
			{
				continue;
			}
			if (Parent == Base)
			{
				return Blueprint->GeneratedClass;
			}
			ChildMatch = ChildMatch ? ChildMatch : Blueprint->GeneratedClass.Get();
		}
		return ChildMatch;
	}

	void Touch(UWidgetBlueprint* Blueprint, bool bStructural)
	{
		// 구조가 바뀌면 스켈레톤을 다시 짜야 변수 · 디자이너 미리보기가 따라온다.
		if (bStructural)
		{
			FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
		}
		else
		{
			FBlueprintEditorUtils::MarkBlueprintAsModified(Blueprint);
		}
	}

	/** 부모 클래스(C++)가 이름으로 받는 위젯 변수(BindWidget · BindWidgetOptional), 부모 쪽부터. */
	TArray<FObjectProperty*> BindProperties(UClass* Parent)
	{
		TArray<UClass*> Chain;
		for (UClass* Class = Parent; Class && Class != UUserWidget::StaticClass(); Class = Class->GetSuperClass())
		{
			Chain.Insert(Class, 0);
		}
		TArray<FObjectProperty*> Out;
		for (UClass* Class : Chain)
		{
			for (TFieldIterator<FObjectProperty> It(Class, EFieldIteratorFlags::ExcludeSuper); It; ++It)
			{
				if (It->PropertyClass && It->PropertyClass->IsChildOf(UWidget::StaticClass())
					&& (It->HasMetaData(TEXT("BindWidget")) || It->HasMetaData(TEXT("BindWidgetOptional"))))
				{
					Out.Add(*It);
				}
			}
		}
		return Out;
	}

	FString Pretty(const FString& Name)
	{
		FString Out = Name;
		for (const TCHAR* Suffix : { TEXT("Text"), TEXT("Button"), TEXT("Label") })
		{
			if (Out.Len() > FCString::Strlen(Suffix) && Out.EndsWith(Suffix))
			{
				Out.LeftChopInline(FCString::Strlen(Suffix));
			}
		}
		return Out;
	}

	/** 부모 C++이 단 배치 힌트(meta). 없으면 빈 문자열. */
	FString Meta(const FProperty* Property, const TCHAR* Key)
	{
		return Property && Property->HasMetaData(Key) ? Property->GetMetaData(Key) : FString();
	}

	FString Meta(const UClass* Class, const TCHAR* Key)
	{
		return (Class && Class->HasMetaData(Key)) ? Class->GetMetaData(Key) : FString();
	}

	/** 선언 종류가 추상(UWidget · UPanelWidget)이면 힌트 · 이름을 보고 알맞은 위젯을 고른다. */
	UClass* PickConcreteClass(UClass* Declared, const FString& Name, const FString& ClassHint)
	{
		if (!ClassHint.IsEmpty())
		{
			// `WBClass` 힌트가 우선(선언 종류에 맞을 때만).
			if (UClass* Hinted = ResolveClass(ClassHint, Declared); Hinted && !Hinted->HasAnyClassFlags(CLASS_Abstract))
			{
				return Hinted;
			}
		}
		if (Declared->IsChildOf(UUserWidget::StaticClass()))
		{
			if (UClass* FromBlueprint = FindWidgetBlueprintClassFor(Declared))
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

	// ------------------------------------------------------------------ 값 넣기

	bool FindEnumValue(const UEnum* Enum, const FString& In, int64& Out)
	{
		int64 Value = Enum->GetValueByNameString(In);
		if (Value != INDEX_NONE)
		{
			Out = Value;
			return true;
		}
		const int32 Count = Enum->NumEnums() - (Enum->ContainsExistingMax() ? 1 : 0);
		for (int32 Index = 0; Index < Count; ++Index)
		{
			// `HAlign_Center`는 `Center`로도, 표시 이름으로도 받는다.
			const FString Short = Enum->GetNameStringByIndex(Index);
			int32 Underscore = INDEX_NONE;
			const FString After = Short.FindChar(TEXT('_'), Underscore) ? Short.Mid(Underscore + 1) : Short;
			if (Short.Equals(In, ESearchCase::IgnoreCase) || After.Equals(In, ESearchCase::IgnoreCase)
				|| Enum->GetDisplayNameTextByIndex(Index).ToString().Equals(In, ESearchCase::IgnoreCase))
			{
				Out = Enum->GetValueByIndex(Index);
				return true;
			}
		}
		return false;
	}

	TArray<float> Numbers(const FString& In)
	{
		return ForgeLayout::Numbers(In);
	}

	bool HexColor(const FString& In, FLinearColor& Out)
	{
		if (!In.StartsWith(TEXT("#")) || (In.Len() != 7 && In.Len() != 9))
		{
			return false;
		}
		Out = FLinearColor::FromSRGBColor(FColor::FromHex(In.Mid(1)));
		return true;
	}

	bool AnchorPreset(const FString& In, FAnchors& Out)
	{
		return ForgeLayout::AnchorPreset(In, Out);
	}

	UObject* FindAsset(const FString& In, UClass* Class)
	{
		if (In.StartsWith(TEXT("/")))
		{
			FString ObjectPath = In.Contains(TEXT(".")) ? In : In + TEXT(".") + FPackageName::GetShortName(In);
			return LoadObject<UObject>(nullptr, *ObjectPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
		}
		TArray<FAssetData> Assets;
		Registry().GetAssetsByClass(Class->GetClassPathName(), Assets, true);
		for (const FAssetData& Asset : Assets)
		{
			if (Asset.AssetName.ToString().Equals(In, ESearchCase::IgnoreCase))
			{
				return Asset.GetAsset();
			}
		}
		return nullptr;
	}

	bool SetValue(FProperty* Property, void* Ptr, const FString& Value, FString& OutError)
	{
		const bool bNone = Value.IsEmpty() || Value.Equals(TEXT("None"), ESearchCase::IgnoreCase);
		if (const FTextProperty* TextProp = CastField<FTextProperty>(Property)) { TextProp->SetPropertyValue(Ptr, FText::FromString(Value)); return true; }
		if (const FStrProperty* StrProp = CastField<FStrProperty>(Property)) { StrProp->SetPropertyValue(Ptr, Value); return true; }
		if (const FNameProperty* NameProp = CastField<FNameProperty>(Property)) { NameProp->SetPropertyValue(Ptr, FName(*Value)); return true; }
		if (const FBoolProperty* BoolProp = CastField<FBoolProperty>(Property)) { BoolProp->SetPropertyValue(Ptr, Value.ToBool()); return true; }

		const UEnum* Enum = nullptr;
		FNumericProperty* Underlying = nullptr;
		if (FEnumProperty* EnumProp = CastField<FEnumProperty>(Property))
		{
			Enum = EnumProp->GetEnum();
			Underlying = EnumProp->GetUnderlyingProperty();
		}
		else if (FByteProperty* ByteProp = CastField<FByteProperty>(Property); ByteProp && ByteProp->Enum)
		{
			Enum = ByteProp->Enum;
			Underlying = ByteProp;
		}
		if (Enum && Underlying)
		{
			int64 EnumValue = 0;
			if (!FindEnumValue(Enum, Value, EnumValue))
			{
				OutError = FString::Printf(TEXT("'%s'는 %s 값이 아니다"), *Value, *Enum->GetName());
				return false;
			}
			Underlying->SetIntPropertyValue(Ptr, EnumValue);
			return true;
		}
		if (const FNumericProperty* NumberProp = CastField<FNumericProperty>(Property))
		{
			double Number = 0.0;
			if (!LexTryParseString(Number, *Value))
			{
				OutError = TEXT("숫자가 아니다");
				return false;
			}
			NumberProp->IsFloatingPoint() ? NumberProp->SetFloatingPointPropertyValue(Ptr, Number)
			                              : NumberProp->SetIntPropertyValue(Ptr, static_cast<int64>(FMath::RoundToDouble(Number)));
			return true;
		}
		if (const FStructProperty* StructProp = CastField<FStructProperty>(Property))
		{
			const UScriptStruct* Struct = StructProp->Struct;
			const TArray<float> N = Numbers(Value);
			FLinearColor Hex;
			const bool bHex = HexColor(Value, Hex);
			if (Struct == TBaseStructure<FSoftClassPath>::Get())
			{
				UClass* Class = bNone ? nullptr : ResolveClass(Value, nullptr);
				if (!bNone && !Class) { OutError = TEXT("클래스를 못 찾았다"); return false; }
				*static_cast<FSoftClassPath*>(Ptr) = FSoftClassPath(Class);
				return true;
			}
			if (Struct == TBaseStructure<FLinearColor>::Get())
			{
				if (bHex) { *static_cast<FLinearColor*>(Ptr) = Hex; return true; }
				if (N.Num() >= 3) { *static_cast<FLinearColor*>(Ptr) = FLinearColor(N[0], N[1], N[2], N.Num() > 3 ? N[3] : 1.f); return true; }
			}
			if (Struct == FSlateColor::StaticStruct())
			{
				if (bHex) { *static_cast<FSlateColor*>(Ptr) = FSlateColor(Hex); return true; }
				if (N.Num() >= 3) { *static_cast<FSlateColor*>(Ptr) = FSlateColor(FLinearColor(N[0], N[1], N[2], N.Num() > 3 ? N[3] : 1.f)); return true; }
			}
			if (Struct == TBaseStructure<FVector2D>::Get() && N.Num() == 2) { *static_cast<FVector2D*>(Ptr) = FVector2D(N[0], N[1]); return true; }
			if (Struct == FMargin::StaticStruct())
			{
				if (N.Num() == 1) { *static_cast<FMargin*>(Ptr) = FMargin(N[0]); return true; }
				if (N.Num() == 2) { *static_cast<FMargin*>(Ptr) = FMargin(N[0], N[1]); return true; }
				if (N.Num() == 4) { *static_cast<FMargin*>(Ptr) = FMargin(N[0], N[1], N[2], N[3]); return true; }
			}
			if (Struct == FAnchors::StaticStruct())
			{
				FAnchors Preset;
				if (AnchorPreset(Value, Preset)) { *static_cast<FAnchors*>(Ptr) = Preset; return true; }
				if (N.Num() == 2) { *static_cast<FAnchors*>(Ptr) = FAnchors(N[0], N[1]); return true; }
				if (N.Num() == 4) { *static_cast<FAnchors*>(Ptr) = FAnchors(N[0], N[1], N[2], N[3]); return true; }
			}
			if (Struct == FSlateChildSize::StaticStruct())
			{
				FSlateChildSize& Size = *static_cast<FSlateChildSize*>(Ptr);
				if (Value.Equals(TEXT("auto"), ESearchCase::IgnoreCase)) { Size.SizeRule = ESlateSizeRule::Automatic; return true; }
				if (Value.Equals(TEXT("fill"), ESearchCase::IgnoreCase)) { Size.SizeRule = ESlateSizeRule::Fill; Size.Value = 1.f; return true; }
				if (N.Num() == 1) { Size.SizeRule = ESlateSizeRule::Fill; Size.Value = N[0]; return true; }
			}
		}
		if (const FClassProperty* ClassProp = CastField<FClassProperty>(Property))
		{
			UClass* Class = bNone ? nullptr : ResolveClass(Value, ClassProp->MetaClass);
			if (!bNone && !Class) { OutError = FString::Printf(TEXT("'%s'는 %s 클래스가 아니다(위젯 블루프린트 이름도 된다)"), *Value, *ClassProp->MetaClass->GetName()); return false; }
			ClassProp->SetObjectPropertyValue(Ptr, Class);
			return true;
		}
		if (const FSoftClassProperty* SoftClassProp = CastField<FSoftClassProperty>(Property))
		{
			UClass* Class = bNone ? nullptr : ResolveClass(Value, SoftClassProp->MetaClass);
			if (!bNone && !Class) { OutError = TEXT("클래스를 못 찾았다"); return false; }
			SoftClassProp->SetObjectPropertyValue(Ptr, Class);
			return true;
		}
		if (const FObjectPropertyBase* ObjectProp = CastField<FObjectPropertyBase>(Property))
		{
			UObject* Asset = bNone ? nullptr : FindAsset(Value, ObjectProp->PropertyClass);
			if (!bNone && (!Asset || !Asset->IsA(ObjectProp->PropertyClass))) { OutError = FString::Printf(TEXT("%s 에셋 '%s'를 못 찾았다"), *ObjectProp->PropertyClass->GetName(), *Value); return false; }
			ObjectProp->SetObjectPropertyValue(Ptr, Asset);
			return true;
		}
		// 그 밖은 언리얼 텍스트 형식 `(X=1,Y=2)`.
		if (Property->ImportText_Direct(*Value, Ptr, nullptr, PPF_None, GLog) == nullptr)
		{
			OutError = FString::Printf(TEXT("%s로 읽을 수 없다(언리얼 형식 예: (X=1,Y=2))"), *Property->GetCPPType());
			return false;
		}
		return true;
	}

	/** `Font.Size` 같은 점 경로. 맨 윗단 값을 넣으면 `bOverride_이름`도 켠다. */
	bool SetByPath(UStruct* Struct, void* Container, const FString& Path, const FString& Value, FString& OutError)
	{
		TArray<FString> Parts;
		Path.ParseIntoArray(Parts, TEXT("."), true);
		UStruct* Owner = Struct;
		void* Target = Container;
		for (int32 Index = 0; Index < Parts.Num(); ++Index)
		{
			FProperty* Prop = FindFProperty<FProperty>(Owner, FName(*Parts[Index]));
			if (!Prop)
			{
				Prop = FindFProperty<FProperty>(Owner, FName(*(TEXT("b") + Parts[Index])));
			}
			if (!Prop)
			{
				TArray<FString> Names;
				for (TFieldIterator<FProperty> It(Owner); It; ++It)
				{
					if (Index > 0 || It->HasAnyPropertyFlags(CPF_Edit))
					{
						Names.Add(It->GetName());
					}
				}
				OutError = FString::Printf(TEXT("%s에 '%s'가 없다. 있는 것: %s"), *Owner->GetName(), *Parts[Index], *FString::Join(Names, TEXT(", ")));
				return false;
			}
			if (Index == Parts.Num() - 1)
			{
				if (!SetValue(Prop, Prop->ContainerPtrToValuePtr<void>(Target), Value, OutError))
				{
					return false;
				}
				if (Index == 0)
				{
					if (const FBoolProperty* Override = CastField<FBoolProperty>(FindFProperty<FProperty>(Owner, FName(*(TEXT("bOverride_") + Prop->GetName())))))
					{
						Override->SetPropertyValue_InContainer(Target, true);
					}
				}
				return true;
			}
			const FStructProperty* StructProp = CastField<FStructProperty>(Prop);
			if (!StructProp)
			{
				OutError = FString::Printf(TEXT("'%s'는 구조체가 아니라 안으로 들어갈 수 없다"), *Parts[Index]);
				return false;
			}
			Target = StructProp->ContainerPtrToValuePtr<void>(Target);
			Owner = StructProp->Struct;
		}
		return false;
	}

	// ------------------------------------------------------------------ 명령 본체

	UWidgetBlueprint* Create(const FString& NameOrPath, UClass* Parent, const FString& Folder)
	{
		FString PackageName = NameOrPath.StartsWith(TEXT("/")) ? NameOrPath : (Folder.IsEmpty() ? DefaultFolder() : Folder) / NameOrPath;
		PackageName.RemoveFromEnd(TEXT("/"));
		const FString AssetName = FPackageName::GetShortName(PackageName);
		if (UWidgetBlueprint* Existing = FindWidgetBlueprint(PackageName))
		{
			return Existing;
		}
		FText Reason;
		if (!FPackageName::IsValidLongPackageName(PackageName, false, &Reason))
		{
			Warn(FString::Printf(TEXT("경로가 잘못됐다: %s (%s)"), *PackageName, *Reason.ToString()));
			return nullptr;
		}
		UPackage* Package = CreatePackage(*PackageName);
		UWidgetBlueprint* Blueprint = Cast<UWidgetBlueprint>(FKismetEditorUtilities::CreateBlueprint(Parent, Package, FName(*AssetName), BPTYPE_Normal,
			UWidgetBlueprint::StaticClass(), UWidgetBlueprintGeneratedClass::StaticClass(), TEXT("WidgetBuilder")));
		if (!Blueprint)
		{
			Warn(FString::Printf(TEXT("만들지 못했다: %s"), *PackageName));
			return nullptr;
		}
		FAssetRegistryModule::AssetCreated(Blueprint);
		Package->MarkPackageDirty();
		Say(FString::Printf(TEXT("만듦: %s (부모 %s)"), *PackageName, *Parent->GetName()));
		return Blueprint;
	}
}

#undef LOCTEXT_NAMESPACE
