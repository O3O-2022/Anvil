#include "ForgeBalance.h"

#include "ForgeOps.h"
#include "ForgeOverrideTable.h"
#include "ForgeSettings.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "Editor.h"
#include "Engine/Blueprint.h"
#include "FileHelpers.h"
#include "Kismet2/BlueprintEditorUtils.h"

namespace
{
	UClass* BaseClass()
	{
		return GetDefault<UForgeSettings>()->BalanceBaseClass.TryLoadClass<UObject>();
	}

	/** 그 클래스 기본값 안의 수치 구조체 주소. */
	void* StatsOf(UObject* Defaults)
	{
		if (!Defaults)
		{
			return nullptr;
		}
		const FStructProperty* Property = FindFProperty<FStructProperty>(Defaults->GetClass(), GetDefault<UForgeSettings>()->BalanceStructProperty);
		return Property ? Property->ContainerPtrToValuePtr<void>(Defaults) : nullptr;
	}

	UObject* DefaultsOf(const FForgeBalanceRow& Row)
	{
		const UBlueprint* Blueprint = Row.Blueprint.Get();
		return Blueprint && Blueprint->GeneratedClass ? Blueprint->GeneratedClass->GetDefaultObject() : nullptr;
	}
}

namespace ForgeBalance
{
	FForgeOverrideTable& Table()
	{
		return FForgeOverrideTable::Get(GetDefault<UForgeSettings>()->BalanceFile);
	}

	const UStruct* StatsStruct()
	{
		const UClass* Base = BaseClass();
		const FStructProperty* Property = Base ? FindFProperty<FStructProperty>(Base, GetDefault<UForgeSettings>()->BalanceStructProperty) : nullptr;
		return Property ? Property->Struct : nullptr;
	}

	TArray<FForgeBalanceRow> CollectRows()
	{
		TArray<FForgeBalanceRow> Rows;
		UClass* Base = BaseClass();
		if (!Base)
		{
			ForgeOps::Warn(TEXT("수치표: 설정의 BalanceBaseClass가 비었거나 못 찾는다(프로젝트 설정 ▸ 플러그인 ▸ Forge)."));
			return Rows;
		}
		const UForgeSettings* Settings = GetDefault<UForgeSettings>();
		IAssetRegistry& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
		TArray<FAssetData> Assets;
		// 블루프린트만 — 이름표(태그)로 부모를 거르면 안 열고도 되지만, 손자 블루프린트는 태그에 조부모가 안 적혀 있어 결국 열어야 한다.
		Registry.GetAssetsByClass(UBlueprint::StaticClass()->GetClassPathName(), Assets, true);
		for (const FAssetData& Asset : Assets)
		{
			if (!Asset.PackagePath.ToString().StartsWith(Settings->BalanceSearchPath))
			{
				continue;
			}
			const FString Name = Asset.AssetName.ToString();
			if (Settings->BalanceExclude.ContainsByPredicate([&Name](const FString& Word) { return !Word.IsEmpty() && Name.Contains(Word); }))
			{
				continue;
			}
			// 부모 태그가 기반 클래스의 자식이 아니면 열지 않는다(수천 개를 다 열면 창이 멈춘다).
			const FString Parent = Asset.GetTagValueRef<FString>(FBlueprintTags::NativeParentClassPath);
			const UClass* NativeParent = Parent.IsEmpty() ? nullptr : FindObject<UClass>(nullptr, *FPackageName::ExportTextPathToObjectPath(Parent));
			if (!NativeParent || !NativeParent->IsChildOf(Base))
			{
				continue;
			}
			UBlueprint* Blueprint = Cast<UBlueprint>(Asset.GetAsset());
			if (!Blueprint || !Blueprint->GeneratedClass || !Blueprint->GeneratedClass->IsChildOf(Base))
			{
				continue;
			}
			Rows.Add({ Blueprint, FForgeOverrideTable::SectionNameOf(Blueprint->GeneratedClass) });
		}
		Rows.Sort([](const FForgeBalanceRow& A, const FForgeBalanceRow& B) { return A.Section < B.Section; });
		return Rows;
	}

	TArray<FString> Columns()
	{
		const UForgeSettings* Settings = GetDefault<UForgeSettings>();
		if (Settings->BalanceColumns.Num() > 0)
		{
			return Settings->BalanceColumns;
		}
		TArray<FString> Found;
		for (const FString& Section : Table().GetSectionNames())
		{
			for (const FString& Key : Table().GetKeys(Section))
			{
				Found.AddUnique(Key);
			}
		}
		return Found;
	}

	FString BlueprintValue(const FForgeBalanceRow& Row, const FString& Column)
	{
		const UStruct* Struct = StatsStruct();
		const void* Stats = StatsOf(DefaultsOf(Row));
		FString Value;
		if (Struct && Stats)
		{
			FForgeOverrideTable::GetField(Struct, Stats, Column, Value);
		}
		return Value;
	}

	FString EffectiveValue(const FForgeBalanceRow& Row, const FString& Column)
	{
		const UStruct* Struct = StatsStruct();
		UObject* Defaults = DefaultsOf(Row);
		const void* Stats = StatsOf(Defaults);
		if (!Struct || !Stats)
		{
			return FString();
		}
		// 기본값을 복사해 그 위에 얹는다 — 클래스 기본값 자체를 더럽히면 표를 고칠 때마다 누적된다.
		TArray<uint8> Copy;
		Copy.SetNumZeroed(Struct->GetStructureSize());
		const UScriptStruct* Script = CastChecked<UScriptStruct>(Struct);
		Script->InitializeStruct(Copy.GetData());
		Script->CopyScriptStruct(Copy.GetData(), Stats);
		Table().Apply(Defaults->GetClass(), BaseClass(), Struct, Copy.GetData());
		FString Value;
		FForgeOverrideTable::GetField(Struct, Copy.GetData(), Column, Value);
		Script->DestroyStruct(Copy.GetData());
		return Value;
	}

	bool IsOverridden(const FForgeBalanceRow& Row, const FString& Column)
	{
		FString Unused;
		return Table().FindValue(Row.Section, Column, Unused);
	}

	void SetValue(const FForgeBalanceRow& Row, const FString& Column, const FString& Value)
	{
		// 표에 이미 적힌 것과 같거나, 블루프린트 값과 같은 값을 새로 적는 것은 무시한다 — 표를 괜히 불리지 않게.
		FString Existing;
		const bool bHad = Table().FindValue(Row.Section, Column, Existing);
		if ((bHad && Existing == Value) || (!bHad && BlueprintValue(Row, Column) == Value))
		{
			return;
		}
		Table().SetValue(Row.Section, Column, Value);
		Table().Save();
		const TArray<FString> Shared = Table().GetSharedWith(Row.Section);
		ForgeOps::Say(FString::Printf(TEXT("수치표: [%s] %s = %s%s"), *Row.Section, *Column, *Value,
			Shared.Num() > 0 ? *FString::Printf(TEXT("  (같은 절: %s 도 바뀜)"), *FString::Join(Shared, TEXT(", "))) : TEXT("")));
		PushToPlaySession();
	}

	void PushToPlaySession()
	{
		const FString& Command = GetDefault<UForgeSettings>()->BalanceReloadCommand;
		if (Command.IsEmpty() || !GEditor || !GEditor->PlayWorld)
		{
			return;
		}
		GEngine->Exec(GEditor->PlayWorld, *Command);
		ForgeOps::Say(FString::Printf(TEXT("플레이 중인 게임에 걸었다: %s"), *Command));
	}

	int32 BakeIntoBlueprints()
	{
		const UStruct* Struct = StatsStruct();
		if (!Struct)
		{
			return 0;
		}
		TArray<UPackage*> Packages;
		for (const FForgeBalanceRow& Row : CollectRows())
		{
			UObject* Defaults = DefaultsOf(Row);
			void* Stats = StatsOf(Defaults);
			if (!Stats)
			{
				continue;
			}
			// 이 절에 적힌 칸만 — 부모 절까지 구우면 자식 블루프린트가 부모 값을 제 것으로 굳혀서 부모를 고쳐도 안 따라온다.
			bool bChanged = false;
			for (const FString& Key : Table().GetKeys(Row.Section))
			{
				FString Value;
				if (Table().FindValue(Row.Section, Key, Value))
				{
					Defaults->Modify();
					bChanged |= FForgeOverrideTable::SetField(Struct, Stats, Key, Value);
				}
			}
			if (bChanged)
			{
				FBlueprintEditorUtils::MarkBlueprintAsModified(Row.Blueprint.Get());
				Packages.Add(Row.Blueprint->GetOutermost());
			}
		}
		if (Packages.Num() > 0)
		{
			UEditorLoadingAndSavingUtils::SavePackages(Packages, true);
		}
		ForgeOps::Say(FString::Printf(TEXT("수치표를 블루프린트 %d개에 구웠다."), Packages.Num()));
		return Packages.Num();
	}

	int32 ImportFromBlueprint(const FForgeBalanceRow& Row, const TArray<FString>& InColumns)
	{
		int32 Count = 0;
		for (const FString& Column : InColumns)
		{
			const FString Value = BlueprintValue(Row, Column);
			if (!Value.IsEmpty())
			{
				Table().SetValue(Row.Section, Column, Value);
				++Count;
			}
		}
		Table().Save();
		ForgeOps::Say(FString::Printf(TEXT("수치표: [%s] 블루프린트 값 %d칸을 가져왔다."), *Row.Section, Count));
		return Count;
	}
}
