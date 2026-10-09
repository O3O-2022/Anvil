#include "ForgeAssetLibrary.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "FileHelpers.h"
#include "UObject/ObjectRedirector.h"
#include "UObject/Package.h"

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
