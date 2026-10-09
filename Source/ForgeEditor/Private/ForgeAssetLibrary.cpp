#include "ForgeAssetLibrary.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "FileHelpers.h"
#include "UObject/ObjectRedirector.h"
#include "UObject/Package.h"
#include "UObject/UObjectHash.h"
#include "Serialization/ArchiveReplaceObjectRef.h"
#include "Engine/Blueprint.h"
#include "Kismet2/KismetEditorUtilities.h"

int32 UForgeAssetLibrary::FixupRedirectors(const TArray<FString>& PackagePaths, TArray<FString>& OutRedirectors)
{
	IAssetRegistry& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
	Registry.WaitForCompletion();
	FARFilter Filter;
	Filter.ClassPaths.Add(UObjectRedirector::StaticClass()->GetClassPathName());
	Filter.bRecursivePaths = true;
	for (const FString& Path : PackagePaths)
	{
		Filter.PackagePaths.Add(FName(*Path));
	}
	TArray<FAssetData> Found;
	Registry.GetAssets(Filter, Found);
	TSet<FName> RedirectorPackages;
	for (const FAssetData& Data : Found)
	{
		RedirectorPackages.Add(Data.PackageName);
		OutRedirectors.Add(Data.PackageName.ToString());
	}
	TArray<UPackage*> ToSave;
	for (const FName& Redirector : RedirectorPackages)
	{
		TArray<FName> Referencers;
		Registry.GetReferencers(Redirector, Referencers);
		for (const FName& Referencer : Referencers)
		{
			// 넘겨주기끼리 가리키는 것은 건너뛴다(같이 지워진다)
			if (RedirectorPackages.Contains(Referencer) || !Referencer.ToString().StartsWith(TEXT("/Game/")))
			{
				continue;
			}
			if (UPackage* Package = LoadPackage(nullptr, *Referencer.ToString(), LOAD_None))
			{
				Package->MarkPackageDirty();
				ToSave.AddUnique(Package);
			}
		}
	}
	if (ToSave.Num() > 0)
	{
		UEditorLoadingAndSavingUtils::SavePackages(ToSave, false);
	}
	UE_LOG(LogTemp, Display, TEXT("[Forge] 넘겨주기 %d개 · 다시 저장한 꾸러미 %d개"), RedirectorPackages.Num(), ToSave.Num());
	return ToSave.Num();
}

int32 UForgeAssetLibrary::ReplaceReferencesInPackage(const FString& PackageName, UObject* From, UObject* To)
{
	UPackage* Package = LoadPackage(nullptr, *PackageName, LOAD_None);
	if (!Package || !From || !To)
	{
		return 0;
	}
	TMap<UObject*, UObject*> Map;
	Map.Add(From, To);
	TArray<UObject*> Objects;
	GetObjectsWithPackage(Package, Objects, true);
	int32 Changed = 0;
	for (UObject* Object : Objects)
	{
		FArchiveReplaceObjectRef<UObject> Replace(Object, Map, EArchiveReplaceObjectFlags::IgnoreOuterRef | EArchiveReplaceObjectFlags::IgnoreArchetypeRef);
		if (Replace.GetCount() > 0)
		{
			++Changed;
			UE_LOG(LogTemp, Display, TEXT("[Forge] 참조 바꿈 %s × %lld"), *Object->GetPathName(), Replace.GetCount());
		}
	}
	if (Changed > 0)
	{
		for (UObject* Object : Objects)
		{
			if (UBlueprint* Blueprint = Cast<UBlueprint>(Object))
			{
				FKismetEditorUtilities::CompileBlueprint(Blueprint);
			}
		}
		Package->MarkPackageDirty();
		UEditorLoadingAndSavingUtils::SavePackages({ Package }, false);
	}
	return Changed;
}
