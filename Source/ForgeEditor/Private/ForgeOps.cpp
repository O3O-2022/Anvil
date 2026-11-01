#include "ForgeOps.h"
#include "ForgeLang.h"

#include "ForgeBalance.h"
#include "ForgeOverrideTable.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "AssetToolsModule.h"
#include "EdGraph/EdGraph.h"
#include "EdGraph/EdGraphNode.h"
#include "EdGraph/EdGraphPin.h"
#include "EdGraphSchema_K2.h"
#include "Editor.h"
#include "EngineUtils.h"
#include "Engine/Blueprint.h"
#include "Engine/BlueprintGeneratedClass.h"
#include "Factories/Factory.h"
#include "FileHelpers.h"
#include "GameFramework/Actor.h"
#include "HAL/IConsoleManager.h"
#include "IAssetTools.h"
#include "K2Node_CallFunction.h"
#include "K2Node_CustomEvent.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetMathLibrary.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "ObjectTools.h"
#include "ScopedTransaction.h"
#include "Subsystems/AssetEditorSubsystem.h"
#include "Subsystems/EditorActorSubsystem.h"
#include "UObject/UObjectIterator.h"

DEFINE_LOG_CATEGORY_STATIC(LogForge, Log, All);

#define LOCTEXT_NAMESPACE "Forge"

namespace
{
	FString JoinFrom(const TArray<FString>& Args, int32 Start)
	{
		FString Out;
		for (int32 i = Start; i < Args.Num(); ++i)
		{
			Out += (i > Start ? TEXT(" ") : TEXT("")) + Args[i];
		}
		// 값에 공백이 있으면 따옴표로 감싸 적는다 — 콘솔은 따옴표를 떼 주지 않으므로 여기서 뗀다.
		if (Out.Len() >= 2 && Out.StartsWith(TEXT("\"")) && Out.EndsWith(TEXT("\"")))
		{
			Out = Out.Mid(1, Out.Len() - 2);
		}
		return Out;
	}

	UWorld* EditorWorld()
	{
		return GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
	}

	/** 클래스 이름(`StaticMeshActor`, `/Script/Engine.StaticMeshActor`) 또는 블루프린트 이름 · 경로. */
	UClass* FindClassByName(const FString& Name)
	{
		if (Name.StartsWith(TEXT("/Script/")))
		{
			return FindObject<UClass>(nullptr, *Name);
		}
		if (UClass* Native = FindFirstObject<UClass>(*Name, EFindFirstObjectOptions::NativeFirst | EFindFirstObjectOptions::EnsureIfAmbiguous))
		{
			return Native;
		}
		// 접두어(A · U)를 붙여 적은 사람을 위해.
		if (Name.Len() > 1 && (Name[0] == TEXT('A') || Name[0] == TEXT('U')) && FChar::IsUpper(Name[1]))
		{
			if (UClass* Stripped = FindFirstObject<UClass>(*Name.Mid(1), EFindFirstObjectOptions::NativeFirst))
			{
				return Stripped;
			}
		}
		if (UBlueprint* Blueprint = ForgeOps::LoadBlueprint(Name))
		{
			return Blueprint->GeneratedClass;
		}
		return nullptr;
	}

	/** `/Game/A/B` → (`/Game/A`, `B`). */
	bool SplitAssetPath(const FString& Path, FString& OutFolder, FString& OutName)
	{
		FString Clean = Path;
		int32 Dot = INDEX_NONE;
		if (Clean.FindChar(TEXT('.'), Dot))
		{
			Clean.LeftInline(Dot);
		}
		if (!Clean.StartsWith(TEXT("/")) || !Clean.Split(TEXT("/"), &OutFolder, &OutName, ESearchCase::CaseSensitive, ESearchDir::FromEnd))
		{
			return false;
		}
		return !OutFolder.IsEmpty() && !OutName.IsEmpty();
	}

	/** 경로를 따라가 마지막 속성과 그 값 주소 · 그것을 가진 객체를 찾는다. 컴포넌트 이름 · 배열 칸(`[2]`) · 객체 속성을 건넌다. */
	bool ResolvePath(UObject* Root, const FString& Path, FProperty*& OutProperty, void*& OutValue, UObject*& OutOwner, FString& OutError)
	{
		TArray<FString> Parts;
		Path.ParseIntoArray(Parts, TEXT("."));
		if (!Root || Parts.Num() == 0)
		{
			OutError = TEXT("빈 경로");
			return false;
		}
		const UStruct* Struct = Root->GetClass();
		void* Container = Root;
		OutOwner = Root;
		for (int32 i = 0; i < Parts.Num(); ++i)
		{
			FString Part = Parts[i];
			int32 Index = INDEX_NONE;
			int32 Bracket = INDEX_NONE;
			if (Part.FindChar(TEXT('['), Bracket) && Part.EndsWith(TEXT("]")))
			{
				Index = FCString::Atoi(*Part.Mid(Bracket + 1, Part.Len() - Bracket - 2));
				Part.LeftInline(Bracket);
			}
			FProperty* Property = FindFProperty<FProperty>(Struct, FName(*Part));
			if (!Property)
			{
				// 액터면 컴포넌트 이름으로 건너갈 수 있다(`Mesh.RelativeScale3D`). 블루프린트에서 더한 컴포넌트도 인스턴스에는 있다.
				if (const AActor* Actor = Cast<AActor>(OutOwner); Actor && Container == OutOwner)
				{
					for (UActorComponent* Component : Actor->GetComponents())
					{
						if (Component && Component->GetName().Equals(Part, ESearchCase::IgnoreCase))
						{
							Struct = Component->GetClass();
							Container = Component;
							OutOwner = Component;
							Property = nullptr;
							break;
						}
					}
					if (OutOwner != Actor)
					{
						if (i + 1 == Parts.Num())
						{
							OutError = FString::Printf(TEXT("%s 은(는) 컴포넌트다 — 그 안의 속성까지 적을 것"), *Part);
							return false;
						}
						continue;
					}
				}
				OutError = FString::Printf(TEXT("%s 에 %s 가 없다"), *Struct->GetName(), *Part);
				return false;
			}
			void* Value = Property->ContainerPtrToValuePtr<void>(Container);
			if (Index != INDEX_NONE)
			{
				const FArrayProperty* Array = CastField<FArrayProperty>(Property);
				if (!Array)
				{
					OutError = FString::Printf(TEXT("%s 는 배열이 아니다"), *Part);
					return false;
				}
				FScriptArrayHelper Helper(Array, Value);
				if (!Helper.IsValidIndex(Index))
				{
					OutError = FString::Printf(TEXT("%s[%d] — 칸이 %d개뿐"), *Part, Index, Helper.Num());
					return false;
				}
				Value = Helper.GetRawPtr(Index);
				Property = Array->Inner;
			}
			if (i + 1 == Parts.Num())
			{
				OutProperty = Property;
				OutValue = Value;
				return true;
			}
			if (const FStructProperty* AsStruct = CastField<FStructProperty>(Property))
			{
				Struct = AsStruct->Struct;
				Container = Value;
			}
			else if (const FObjectPropertyBase* AsObject = CastField<FObjectPropertyBase>(Property))
			{
				UObject* Sub = AsObject->GetObjectPropertyValue(Value);
				if (!Sub)
				{
					OutError = FString::Printf(TEXT("%s 가 비어 있다(None)"), *Part);
					return false;
				}
				Struct = Sub->GetClass();
				Container = Sub;
				OutOwner = Sub;
			}
			else
			{
				OutError = FString::Printf(TEXT("%s 안으로 들어갈 수 없다"), *Part);
				return false;
			}
		}
		return false;
	}

	/** 사람이 적기 쉬운 벡터 꼴(`1, 2, 3`)을 언리얼 텍스트 꼴로. */
	FString NormalizeValue(const FProperty* Property, const FString& Value)
	{
		const FStructProperty* AsStruct = CastField<FStructProperty>(Property);
		if (!AsStruct || Value.StartsWith(TEXT("(")))
		{
			return Value;
		}
		TArray<FString> N;
		Value.ParseIntoArray(N, TEXT(","));
		for (FString& Part : N)
		{
			Part.TrimStartAndEndInline();
		}
		const UScriptStruct* S = AsStruct->Struct;
		auto Pick = [&N](int32 i) { return N.IsValidIndex(i) ? N[i] : (N.Num() == 1 ? N[0] : FString(TEXT("0"))); };
		if (S == TBaseStructure<FVector>::Get())
		{
			return FString::Printf(TEXT("(X=%s,Y=%s,Z=%s)"), *Pick(0), *Pick(1), *Pick(2));
		}
		if (S == TBaseStructure<FVector2D>::Get())
		{
			return FString::Printf(TEXT("(X=%s,Y=%s)"), *Pick(0), *Pick(1));
		}
		if (S == TBaseStructure<FRotator>::Get())
		{
			return FString::Printf(TEXT("(Pitch=%s,Yaw=%s,Roll=%s)"), *Pick(0), *Pick(1), *Pick(2));
		}
		if (S == TBaseStructure<FLinearColor>::Get())
		{
			return FString::Printf(TEXT("(R=%s,G=%s,B=%s,A=%s)"), *Pick(0), *Pick(1), *Pick(2), N.Num() > 3 ? *N[3] : TEXT("1"));
		}
		return Value;
	}

	FString Clip(const FString& Text, int32 Max = 140)
	{
		return Text.Len() > Max ? Text.Left(Max) + TEXT("…") : Text;
	}

	/** 편집할 수 있는 속성들을 한 줄씩. `bOnlyChanged`면 부모 클래스 기본값과 다른 것만. */
	void DumpProperties(UObject* Object, const FString& Filter, bool bOnlyChanged)
	{
		const UObject* Parent = nullptr;
		if (bOnlyChanged && Object->HasAnyFlags(RF_ClassDefaultObject) && Object->GetClass()->GetSuperClass())
		{
			Parent = Object->GetClass()->GetSuperClass()->GetDefaultObject();
		}
		int32 Count = 0;
		for (TFieldIterator<FProperty> It(Object->GetClass()); It; ++It)
		{
			const FProperty* Property = *It;
			if (!Property->HasAnyPropertyFlags(CPF_Edit) || Property->HasAnyPropertyFlags(CPF_Deprecated))
			{
				continue;
			}
			const FString Name = Property->GetName();
			if (!Filter.IsEmpty() && !Name.Contains(Filter))
			{
				continue;
			}
			if (Parent && Property->GetOwnerClass() && Parent->GetClass()->IsChildOf(Property->GetOwnerClass())
				&& Property->Identical_InContainer(Object, Parent))
			{
				continue;
			}
			FString Value;
			Property->ExportTextItem_InContainer(Value, Object, nullptr, nullptr, PPF_None);
			ForgeOps::Say(FString::Printf(TEXT("  %s = %s"), *Name, *Clip(Value)));
			++Count;
		}
		ForgeOps::Say(FString::Printf(TEXT("(%d개)"), Count));
	}

	AActor* FindActor(const FString& LabelOrName)
	{
		UWorld* World = EditorWorld();
		if (!World)
		{
			return nullptr;
		}
		for (TActorIterator<AActor> It(World); It; ++It)
		{
			if (It->GetActorLabel().Equals(LabelOrName, ESearchCase::IgnoreCase) || It->GetName().Equals(LabelOrName, ESearchCase::IgnoreCase))
			{
				return *It;
			}
		}
		return nullptr;
	}

	UEdGraph* FindGraph(UBlueprint* Blueprint, const FString& Name)
	{
		for (UEdGraph* Graph : ForgeOps::GetGraphs(Blueprint))
		{
			if (Graph->GetName().Equals(Name, ESearchCase::IgnoreCase))
			{
				return Graph;
			}
		}
		return nullptr;
	}

	UEdGraphPin* FindPin(UEdGraphNode* Node, const FString& Name)
	{
		for (UEdGraphPin* Pin : Node->Pins)
		{
			if (Pin && !Pin->bHidden && (Pin->PinName.ToString().Equals(Name, ESearchCase::IgnoreCase)
				|| Pin->GetDisplayName().ToString().Equals(Name, ESearchCase::IgnoreCase)))
			{
				return Pin;
			}
		}
		return nullptr;
	}

	/** `#3:then` → 노드와 핀. */
	UEdGraphPin* FindNodePin(UBlueprint* Blueprint, const FString& Spec)
	{
		FString NodePart, PinPart;
		if (!Spec.Split(TEXT(":"), &NodePart, &PinPart))
		{
			ForgeOps::Warn(FString::Printf(TEXT("노드:핀 꼴로 — %s"), *Spec));
			return nullptr;
		}
		UEdGraphNode* Node = ForgeOps::FindNode(Blueprint, NodePart);
		if (!Node)
		{
			ForgeOps::Warn(FString::Printf(TEXT("노드 없음: %s"), *NodePart));
			return nullptr;
		}
		UEdGraphPin* Pin = FindPin(Node, PinPart);
		if (!Pin)
		{
			ForgeOps::Warn(FString::Printf(TEXT("핀 없음: %s (노드 %s)"), *PinPart, *NodePart));
		}
		return Pin;
	}

	FEdGraphPinType ParsePinType(const FString& Type, bool& bOk)
	{
		bOk = true;
		FEdGraphPinType PinType;
		FString Kind = Type, Sub;
		Type.Split(TEXT(":"), &Kind, &Sub);
		Kind = Kind.ToLower();
		if (Kind == TEXT("bool")) { PinType.PinCategory = UEdGraphSchema_K2::PC_Boolean; }
		else if (Kind == TEXT("int")) { PinType.PinCategory = UEdGraphSchema_K2::PC_Int; }
		else if (Kind == TEXT("int64")) { PinType.PinCategory = UEdGraphSchema_K2::PC_Int64; }
		else if (Kind == TEXT("float") || Kind == TEXT("double") || Kind == TEXT("real"))
		{
			PinType.PinCategory = UEdGraphSchema_K2::PC_Real;
			PinType.PinSubCategory = UEdGraphSchema_K2::PC_Double;
		}
		else if (Kind == TEXT("string")) { PinType.PinCategory = UEdGraphSchema_K2::PC_String; }
		else if (Kind == TEXT("name")) { PinType.PinCategory = UEdGraphSchema_K2::PC_Name; }
		else if (Kind == TEXT("text")) { PinType.PinCategory = UEdGraphSchema_K2::PC_Text; }
		else if (Kind == TEXT("vector") || Kind == TEXT("rotator") || Kind == TEXT("transform") || Kind == TEXT("color"))
		{
			PinType.PinCategory = UEdGraphSchema_K2::PC_Struct;
			PinType.PinSubCategoryObject = Kind == TEXT("vector") ? TBaseStructure<FVector>::Get()
				: Kind == TEXT("rotator") ? TBaseStructure<FRotator>::Get()
				: Kind == TEXT("transform") ? TBaseStructure<FTransform>::Get()
				: TBaseStructure<FLinearColor>::Get();
		}
		else if (Kind == TEXT("object") || Kind == TEXT("class"))
		{
			UClass* Class = Sub.IsEmpty() ? UObject::StaticClass() : FindClassByName(Sub);
			PinType.PinCategory = Kind == TEXT("object") ? UEdGraphSchema_K2::PC_Object : UEdGraphSchema_K2::PC_Class;
			PinType.PinSubCategoryObject = Class;
			bOk = Class != nullptr;
		}
		else
		{
			bOk = false;
		}
		return PinType;
	}

	void SaveAsset(UObject* Asset)
	{
		if (Asset)
		{
			UEditorLoadingAndSavingUtils::SavePackages({ Asset->GetOutermost() }, false);
		}
	}

	struct FCommandHelp
	{
		const TCHAR* Name;
		const TCHAR* Usage;
	};

	/** 명령 · 쓰는 법. 도움말과 등록이 이 표 하나를 본다 — 둘이 어긋나지 않게. */
	const FCommandHelp CommandTable[] = {
		{ TEXT("Help"), TEXT("[명령] — 명령 목록 / 한 명령의 쓰는 법") },
		{ TEXT("Run"), TEXT("<파일> — 명령 파일을 차례로(한 줄 한 명령, `wait 초`, `#` 주석)") },
		{ TEXT("Lang"), TEXT("<en|ko|auto|reload> — 창 · 메시지 언어(auto = 에디터 언어). 열린 창은 다시 열면 바뀐다") },
		{ TEXT("Batch"), TEXT("<명령> | <명령> | … — 한 줄에 여러 명령을 차례로(`wait 초`도 된다)") },
		{ TEXT("Asset.List"), TEXT("<폴더> [클래스] — 에셋 목록(하위 폴더 포함)") },
		{ TEXT("Asset.Find"), TEXT("<이름 일부> — /Game 전체에서 이름으로") },
		{ TEXT("Asset.Create"), TEXT("<클래스> <경로> — 팩토리로 새 에셋(머티리얼 · 데이터 에셋 · 사운드 큐 …)") },
		{ TEXT("Asset.Duplicate"), TEXT("<원본> <새 경로>") },
		{ TEXT("Asset.Rename"), TEXT("<원본> <새 경로> — 참조도 따라 고친다(리디렉터)") },
		{ TEXT("Asset.Delete"), TEXT("<경로> [force] — 참조가 있으면 거절(force면 강제)") },
		{ TEXT("Asset.Get"), TEXT("<경로> [속성 경로|거르기] — 속성 읽기(블루프린트면 클래스 기본값)") },
		{ TEXT("Asset.Set"), TEXT("<경로> <속성 경로> <값> — 속성 쓰기. 벡터는 `1, 2, 3`") },
		{ TEXT("Asset.SetAll"), TEXT("<폴더> <클래스> <속성 경로> <값> [dry] — 폴더(하위 포함)의 그 클래스 에셋 전부에 같은 값(dry = 바뀔 것만 보기)") },
		{ TEXT("Asset.Save"), TEXT("<경로|dirty> — 저장 / 더러운 것 전부") },
		{ TEXT("Asset.Refs"), TEXT("<경로> — 이것을 쓰는 것 · 이것이 쓰는 것") },
		{ TEXT("Asset.Open"), TEXT("<경로> — 에디터로 연다") },
		{ TEXT("BP.Create"), TEXT("<부모 클래스> <경로> — 블루프린트를 만든다") },
		{ TEXT("BP.Defaults"), TEXT("<블루프린트> [changed] [거르기] — 클래스 기본값(changed = 부모와 다른 것만)") },
		{ TEXT("BP.Set"), TEXT("<블루프린트> <속성 경로> <값> — 클래스 기본값 쓰기(Stats.Combat.Damage 30)") },
		{ TEXT("BP.Vars"), TEXT("<블루프린트> — 변수와 기본값") },
		{ TEXT("BP.AddVar"), TEXT("<블루프린트> <이름> <bool|int|float|string|name|text|vector|rotator|transform|color|object:클래스|class:클래스> [기본값]") },
		{ TEXT("BP.Graphs"), TEXT("<블루프린트> — 그래프 목록") },
		{ TEXT("BP.Nodes"), TEXT("<블루프린트> [그래프] [거르기] — 노드 · 핀 · 기본값 · 연결") },
		{ TEXT("BP.NodeSet"), TEXT("<블루프린트> <노드> <속성.경로> <값> — 노드 속성 쓰기(애님 노드의 공간 · 모드)") },
		{ TEXT("BP.NodeProps"), TEXT("<블루프린트> <노드> [거르기] — 핀이 아닌 노드 속성(애님 노드의 공간 · 모드)") },
		{ TEXT("BP.Pin"), TEXT("<블루프린트> <노드> <핀> <값> — 핀 기본값(노드 = #번호 또는 GUID 앞 8자)") },
		{ TEXT("BP.AddCall"), TEXT("<블루프린트> <그래프> <클래스.함수|함수> [x y] — 함수 호출 노드") },
		{ TEXT("BP.AddEvent"), TEXT("<블루프린트> <이름> — 커스텀 이벤트 노드(이벤트 그래프)") },
		{ TEXT("BP.Link"), TEXT("<블루프린트> <노드:핀> <노드:핀> — 잇기") },
		{ TEXT("BP.Unlink"), TEXT("<블루프린트> <노드:핀> — 그 핀의 연결을 전부 끊기") },
		{ TEXT("BP.DeleteNode"), TEXT("<블루프린트> <노드>") },
		{ TEXT("BP.Compile"), TEXT("<블루프린트>") },
		{ TEXT("BP.Save"), TEXT("<블루프린트>") },
		{ TEXT("BP.Open"), TEXT("<블루프린트> [노드] — 블루프린트 에디터로(노드를 주면 그 노드로)") },
		{ TEXT("Actor.List"), TEXT("[거르기] — 지금 레벨의 액터") },
		{ TEXT("Actor.Spawn"), TEXT("<클래스|블루프린트> <x> <y> <z> [yaw] [이름표]") },
		{ TEXT("Actor.Delete"), TEXT("<이름표>") },
		{ TEXT("Actor.Get"), TEXT("<이름표> [속성 경로|거르기]") },
		{ TEXT("Actor.Set"), TEXT("<이름표> <속성 경로> <값> — 컴포넌트는 `Mesh.RelativeScale3D`처럼") },
		{ TEXT("Actor.Move"), TEXT("<이름표> <x> <y> <z> [yaw]") },
		{ TEXT("Actor.Select"), TEXT("<이름표>") },
		{ TEXT("Level.Open"), TEXT("<맵 경로>") },
		{ TEXT("Level.Save"), TEXT("— 지금 레벨 저장") },
		{ TEXT("Balance.Show"), TEXT("[블루프린트] — 수치표(설정의 기반 클래스 × 칸). *는 표가 정한 값") },
		{ TEXT("Balance.Set"), TEXT("<블루프린트> <칸> <값> — 수치표에 적고 저장, 플레이 중이면 바로 적용") },
		{ TEXT("Balance.Bake"), TEXT("— 표의 값을 블루프린트 기본값에 구워 저장") },
		{ TEXT("Balance.Import"), TEXT("<블루프린트> [칸…] — 블루프린트의 지금 값을 표로 가져오기") },
	};
}

namespace ForgeOps
{
	FForgeLogEvent& OnLog()
	{
		static FForgeLogEvent Event;
		return Event;
	}

	void Say(const FString& InMessage)
	{
		const FString Message = FForgeLang::Tr(InMessage);
		UE_LOG(LogForge, Display, TEXT("%s"), *Message);
		OnLog().Broadcast(Message, false);
	}

	void Warn(const FString& InMessage)
	{
		const FString Message = FForgeLang::Tr(InMessage);
		UE_LOG(LogForge, Warning, TEXT("%s"), *Message);
		OnLog().Broadcast(Message, true);
	}

	TArray<FString> GetCommandNames()
	{
		TArray<FString> Names;
		for (const FCommandHelp& Help : CommandTable)
		{
			Names.Add(Help.Name);
		}
		return Names;
	}

	UObject* LoadAssetByName(const FString& NameOrPath)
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
			return StaticLoadObject(UObject::StaticClass(), nullptr, *ObjectPath, nullptr, LOAD_NoWarn);
		}
		// 이름만 — 레지스트리에서 찾는다. 같은 이름이 여럿이면 첫 것(경고).
		IAssetRegistry& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
		TArray<FAssetData> Assets;
		Registry.GetAssetsByPath(TEXT("/Game"), Assets, true);
		TArray<FAssetData*> Matches;
		for (FAssetData& Asset : Assets)
		{
			if (Asset.AssetName.ToString().Equals(NameOrPath, ESearchCase::IgnoreCase))
			{
				Matches.Add(&Asset);
			}
		}
		if (Matches.Num() > 1)
		{
			Warn(FString::Printf(TEXT("%s 가 %d개 — 첫 것(%s)을 쓴다. 경로로 적으면 정확하다."), *NameOrPath, Matches.Num(), *Matches[0]->GetObjectPathString()));
		}
		return Matches.Num() > 0 ? Matches[0]->GetAsset() : nullptr;
	}

	UBlueprint* LoadBlueprint(const FString& NameOrPath)
	{
		return Cast<UBlueprint>(LoadAssetByName(NameOrPath));
	}

	UObject* EditTargetOf(UObject* Asset)
	{
		if (const UBlueprint* Blueprint = Cast<UBlueprint>(Asset))
		{
			if (!Blueprint->GeneratedClass)
			{
				FKismetEditorUtilities::CompileBlueprint(const_cast<UBlueprint*>(Blueprint));
			}
			return Blueprint->GeneratedClass ? Blueprint->GeneratedClass->GetDefaultObject() : nullptr;
		}
		return Asset;
	}

	bool SetProperty(UObject* Object, const FString& Path, const FString& Value, FString& OutError)
	{
		FProperty* Property = nullptr;
		void* ValuePtr = nullptr;
		UObject* Owner = nullptr;
		if (!ResolvePath(Object, Path, Property, ValuePtr, Owner, OutError))
		{
			return false;
		}
		Owner->Modify();
		Owner->PreEditChange(Property);
		const FString Text = NormalizeValue(Property, Value);
		if (!Property->ImportText_Direct(*Text, ValuePtr, Owner, PPF_None))
		{
			OutError = FString::Printf(TEXT("값을 못 읽음: %s = %s"), *Path, *Value);
			return false;
		}
		FPropertyChangedEvent Event(Property, EPropertyChangeType::ValueSet);
		Owner->PostEditChangeProperty(Event);
		Owner->MarkPackageDirty();
		return true;
	}

	bool GetProperty(UObject* Object, const FString& Path, FString& OutValue)
	{
		FProperty* Property = nullptr;
		void* ValuePtr = nullptr;
		UObject* Owner = nullptr;
		FString Error;
		if (!ResolvePath(Object, Path, Property, ValuePtr, Owner, Error))
		{
			OutValue = Error;
			return false;
		}
		OutValue.Reset();
		Property->ExportTextItem_Direct(OutValue, ValuePtr, nullptr, Owner, PPF_None);
		return true;
	}

	TArray<UEdGraph*> GetGraphs(UBlueprint* Blueprint)
	{
		TArray<UEdGraph*> Graphs;
		if (Blueprint)
		{
			Blueprint->GetAllGraphs(Graphs);
		}
		return Graphs;
	}

	FString NodeId(UBlueprint* Blueprint, const UEdGraphNode* Node)
	{
		int32 Index = 0;
		for (UEdGraph* Graph : GetGraphs(Blueprint))
		{
			for (const UEdGraphNode* Each : Graph->Nodes)
			{
				if (Each == Node)
				{
					return FString::Printf(TEXT("#%d %s"), Index, *Node->NodeGuid.ToString().Left(8));
				}
				++Index;
			}
		}
		return Node ? Node->NodeGuid.ToString().Left(8) : FString();
	}

	UEdGraphNode* FindNode(UBlueprint* Blueprint, const FString& Id)
	{
		const bool bByIndex = Id.StartsWith(TEXT("#"));
		const int32 Wanted = bByIndex ? FCString::Atoi(*Id.Mid(1)) : INDEX_NONE;
		int32 Index = 0;
		for (UEdGraph* Graph : GetGraphs(Blueprint))
		{
			for (UEdGraphNode* Node : Graph->Nodes)
			{
				if (bByIndex ? Index == Wanted : Node->NodeGuid.ToString().StartsWith(Id, ESearchCase::IgnoreCase))
				{
					return Node;
				}
				++Index;
			}
		}
		return nullptr;
	}

	FString PinDefaultText(const UEdGraphPin* Pin)
	{
		if (!Pin)
		{
			return FString();
		}
		if (Pin->DefaultObject)
		{
			return Pin->DefaultObject->GetPathName();
		}
		if (!Pin->DefaultTextValue.IsEmpty())
		{
			return Pin->DefaultTextValue.ToString();
		}
		return Pin->DefaultValue;
	}

	bool SetPinDefault(UBlueprint* Blueprint, UEdGraphPin* Pin, const FString& Value, FString& OutError)
	{
		const UEdGraphSchema_K2* K2 = GetDefault<UEdGraphSchema_K2>();
		if (!Pin || Pin->Direction != EGPD_Input || Pin->LinkedTo.Num() > 0)
		{
			OutError = TEXT("입력 핀이 아니거나 이미 이어져 있다(이어진 핀은 기본값을 안 쓴다)");
			return false;
		}
		const FScopedTransaction Transaction(FForgeLang::Text(TEXT("Forge: 핀 기본값")));
		Pin->Modify();
		const FName Category = Pin->PinType.PinCategory;
		if (Category == UEdGraphSchema_K2::PC_Object || Category == UEdGraphSchema_K2::PC_Class || Category == UEdGraphSchema_K2::PC_Interface
			|| Category == UEdGraphSchema_K2::PC_SoftObject || Category == UEdGraphSchema_K2::PC_SoftClass)
		{
			UObject* Object = Value.IsEmpty() || Value == TEXT("None") ? nullptr
				: Category == UEdGraphSchema_K2::PC_Class || Category == UEdGraphSchema_K2::PC_SoftClass ? (UObject*)FindClassByName(Value)
				: LoadAssetByName(Value);
			if (!Object && !Value.IsEmpty() && Value != TEXT("None"))
			{
				OutError = FString::Printf(TEXT("못 찾음: %s"), *Value);
				return false;
			}
			const FString Invalid = K2->IsPinDefaultValid(Pin, FString(), Object, FText::GetEmpty());
			if (!Invalid.IsEmpty())
			{
				OutError = Invalid;
				return false;
			}
			K2->TrySetDefaultObject(*Pin, Object);
		}
		else if (Category == UEdGraphSchema_K2::PC_Text)
		{
			K2->TrySetDefaultText(*Pin, FText::FromString(Value));
		}
		else
		{
			FString Text = Value;
			// 벡터 · 회전 핀은 "1,2,3" 꼴 — 사람이 적은 공백만 뗀다.
			if (Category == UEdGraphSchema_K2::PC_Struct)
			{
				Text.ReplaceInline(TEXT(" "), TEXT(""));
			}
			const FString Invalid = K2->IsPinDefaultValid(Pin, Text, nullptr, FText::GetEmpty());
			if (!Invalid.IsEmpty())
			{
				OutError = Invalid;
				return false;
			}
			K2->TrySetDefaultValue(*Pin, Text);
		}
		TouchBlueprint(Blueprint, false);
		return true;
	}

	void TouchBlueprint(UBlueprint* Blueprint, bool bStructural)
	{
		if (!Blueprint)
		{
			return;
		}
		if (bStructural)
		{
			FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
		}
		else
		{
			FBlueprintEditorUtils::MarkBlueprintAsModified(Blueprint);
		}
		// 노드 · 핀을 고쳤으면 컴파일해야 게임이 새 값을 쓴다. 클래스 기본값만 바꿨으면 컴파일이 필요 없다(호출자가 거짓으로 부른다).
		FKismetEditorUtilities::CompileBlueprint(Blueprint);
		if (Blueprint->Status == BS_Error)
		{
			Warn(FString::Printf(TEXT("컴파일 오류: %s — 블루프린트 에디터의 컴파일러 결과를 볼 것"), *Blueprint->GetName()));
		}
	}

	void RunScriptLines(const TArray<FString>& Lines);

	void Run(const FString& Command, const TArray<FString>& Args)
	{
		auto Need = [&Args, &Command](int32 Count) -> bool
		{
			if (Args.Num() >= Count)
			{
				return true;
			}
			for (const FCommandHelp& Help : CommandTable)
			{
				if (Command.Equals(Help.Name, ESearchCase::IgnoreCase))
				{
					Warn(FString::Printf(TEXT("Forge.%s %s"), Help.Name, *FForgeLang::Tr(Help.Usage)));
				}
			}
			return false;
		};
		IAssetTools& AssetTools = FModuleManager::LoadModuleChecked<FAssetToolsModule>(TEXT("AssetTools")).Get();
		IAssetRegistry& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();

		// ------------------------------------------------------------------ 도움말 · 스크립트
		if (Command == TEXT("Help"))
		{
			for (const FCommandHelp& Help : CommandTable)
			{
				if (Args.Num() == 0 || FString(Help.Name).Contains(Args[0]))
				{
					Say(FString::Printf(TEXT("Forge.%-16s %s"), Help.Name, *FForgeLang::Tr(Help.Usage)));
				}
			}
			if (Args.Num() == 0)
			{
				Say(TEXT("위젯은 WB.Help, 레벨은 LB.List · LB.Check. 창: 도구 ▸ Forge."));
			}
		}
		else if (Command == TEXT("Run"))
		{
			if (!Need(1))
			{
				return;
			}
			FString Path = Args[0];
			if (FPaths::IsRelative(Path))
			{
				Path = FPaths::Combine(FPaths::ProjectDir(), Path);
			}
			TArray<FString> Lines;
			if (!FFileHelper::LoadFileToStringArray(Lines, *Path))
			{
				Warn(FString::Printf(TEXT("못 읽음: %s"), *Path));
				return;
			}
			RunScriptLines(Lines);
		}
		else if (Command == TEXT("Lang"))
		{
			if (Args.Num() > 0 && Args[0].Equals(TEXT("reload"), ESearchCase::IgnoreCase))
			{
				FForgeLang::Reload();
			}
			else if (Args.Num() > 0)
			{
				FForgeLang::SetLanguage(Args[0]);
			}
			Say(FString::Printf(TEXT("Language: %s (%s) — reopen the Anvil window to refresh labels"), *FForgeLang::GetLanguageSetting(),
				FForgeLang::IsEnglish() ? TEXT("English") : TEXT("한국어")));
		}
		else if (Command == TEXT("Batch"))
		{
			if (!Need(1))
			{
				return;
			}
			// 콘솔 · 부탁 파일 한 줄에 몇 단계를 묶으려고. 구분은 `|` — `;`는 RunLine이 주석으로 읽고, `,`는 값(벡터) 안에 든다.
			TArray<FString> Lines;
			JoinFrom(Args, 0).ParseIntoArray(Lines, TEXT("|"), true);
			RunScriptLines(Lines);
		}
		// ------------------------------------------------------------------ 에셋
		else if (Command == TEXT("Asset.List") || Command == TEXT("Asset.Find"))
		{
			if (!Need(1))
			{
				return;
			}
			const bool bFind = Command == TEXT("Asset.Find");
			TArray<FAssetData> Assets;
			Registry.GetAssetsByPath(bFind ? FName(TEXT("/Game")) : FName(*Args[0]), Assets, true);
			const FString ClassFilter = !bFind && Args.Num() > 1 ? Args[1] : FString();
			int32 Count = 0;
			for (const FAssetData& Asset : Assets)
			{
				if (bFind && !Asset.AssetName.ToString().Contains(Args[0]))
				{
					continue;
				}
				if (!ClassFilter.IsEmpty() && !Asset.AssetClassPath.GetAssetName().ToString().Contains(ClassFilter))
				{
					continue;
				}
				if (++Count <= 300)
				{
					Say(FString::Printf(TEXT("  %-24s %s"), *Asset.AssetClassPath.GetAssetName().ToString(), *Asset.PackageName.ToString()));
				}
			}
			Say(FString::Printf(TEXT("(%d개%s)"), Count, Count > 300 ? TEXT(", 300개만 보임") : TEXT("")));
		}
		else if (Command == TEXT("Asset.Create"))
		{
			if (!Need(2))
			{
				return;
			}
			UClass* Class = FindClassByName(Args[0]);
			FString Folder, Name;
			if (!Class || !SplitAssetPath(Args[1], Folder, Name))
			{
				Warn(FString::Printf(TEXT("클래스(%s) 또는 경로(%s)가 틀렸다"), *Args[0], *Args[1]));
				return;
			}
			// 그 클래스를 새로 만들 수 있는 팩토리. 정확히 그 클래스를 만드는 것을 먼저, 없으면 부모 클래스를 만드는 것.
			UClass* FactoryClass = nullptr;
			for (TObjectIterator<UClass> It; It; ++It)
			{
				if (!It->IsChildOf(UFactory::StaticClass()) || It->HasAnyClassFlags(CLASS_Abstract | CLASS_Deprecated))
				{
					continue;
				}
				const UFactory* Default = It->GetDefaultObject<UFactory>();
				if (!Default->CanCreateNew() || !Default->SupportedClass)
				{
					continue;
				}
				if (Default->SupportedClass == Class)
				{
					FactoryClass = *It;
					break;
				}
				if (!FactoryClass && Class->IsChildOf(Default->SupportedClass))
				{
					FactoryClass = *It;
				}
			}
			if (!FactoryClass)
			{
				Warn(FString::Printf(TEXT("%s 를 새로 만드는 팩토리가 없다(블루프린트는 Forge.BP.Create)"), *Class->GetName()));
				return;
			}
			UFactory* Factory = NewObject<UFactory>(GetTransientPackage(), FactoryClass);
			// 데이터 에셋 팩토리처럼 "무슨 종류를 만들지"를 속성으로 받는 팩토리가 있다 — 이름이 *Class인 클래스 속성에 넣어 준다.
			for (TFieldIterator<FClassProperty> It(FactoryClass); It; ++It)
			{
				if (It->GetName().EndsWith(TEXT("Class")) && Class->IsChildOf(It->MetaClass))
				{
					It->SetObjectPropertyValue_InContainer(Factory, Class);
				}
			}
			UObject* Created = AssetTools.CreateAsset(Name, Folder, Class, Factory);
			if (!Created)
			{
				Warn(TEXT("만들지 못했다(같은 이름이 있거나 팩토리가 거절)."));
				return;
			}
			SaveAsset(Created);
			Say(FString::Printf(TEXT("만들었다: %s (%s)"), *Created->GetPathName(), *FactoryClass->GetName()));
		}
		else if (Command == TEXT("Asset.Duplicate"))
		{
			if (!Need(2))
			{
				return;
			}
			UObject* Source = LoadAssetByName(Args[0]);
			FString Folder, Name;
			if (!Source || !SplitAssetPath(Args[1], Folder, Name))
			{
				Warn(TEXT("원본 또는 새 경로가 틀렸다"));
				return;
			}
			if (UObject* Copy = AssetTools.DuplicateAsset(Name, Folder, Source))
			{
				SaveAsset(Copy);
				Say(FString::Printf(TEXT("복제: %s"), *Copy->GetPathName()));
			}
		}
		else if (Command == TEXT("Asset.Rename"))
		{
			if (!Need(2))
			{
				return;
			}
			UObject* Source = LoadAssetByName(Args[0]);
			FString Folder, Name;
			if (!Source || !SplitAssetPath(Args[1], Folder, Name))
			{
				Warn(TEXT("원본 또는 새 경로가 틀렸다"));
				return;
			}
			TArray<FAssetRenameData> Renames;
			Renames.Emplace(Source, Folder, Name);
			Say(AssetTools.RenameAssets(Renames) ? FString::Printf(TEXT("옮김: %s/%s"), *Folder, *Name) : FString(TEXT("옮기지 못했다")));
		}
		else if (Command == TEXT("Asset.Delete"))
		{
			if (!Need(1))
			{
				return;
			}
			UObject* Asset = LoadAssetByName(Args[0]);
			if (!Asset)
			{
				Warn(FString::Printf(TEXT("없음: %s"), *Args[0]));
				return;
			}
			const bool bForce = Args.Num() > 1 && Args[1].Equals(TEXT("force"), ESearchCase::IgnoreCase);
			TArray<FName> Referencers;
			Registry.GetReferencers(Asset->GetOutermost()->GetFName(), Referencers);
			Referencers.Remove(Asset->GetOutermost()->GetFName());
			// **쓰이는 에셋은 그냥 지우지 않는다.** 지우면 쓰던 쪽이 조용히 None이 된다 — 맵에 놓인 액터가 사라지거나 총이 메쉬를 잃는다.
			if (Referencers.Num() > 0 && !bForce)
			{
				Warn(FString::Printf(TEXT("%d곳에서 쓰인다 — 안 지웠다(force를 붙이면 강제):"), Referencers.Num()));
				for (const FName& Ref : Referencers)
				{
					Warn(FString::Printf(TEXT("  %s"), *Ref.ToString()));
				}
				return;
			}
			const int32 Deleted = bForce ? ObjectTools::ForceDeleteObjects({ Asset }, false) : ObjectTools::DeleteObjects({ Asset }, false);
			Say(Deleted > 0 ? FString::Printf(TEXT("지웠다: %s"), *Args[0]) : FString(TEXT("지우지 못했다(메모리에서 쓰는 중일 수 있다)")));
		}
		else if (Command == TEXT("Asset.Get") || Command == TEXT("Asset.Set"))
		{
			const bool bSet = Command == TEXT("Asset.Set");
			if (!Need(bSet ? 3 : 1))
			{
				return;
			}
			UObject* Target = EditTargetOf(LoadAssetByName(Args[0]));
			if (!Target)
			{
				Warn(FString::Printf(TEXT("없음: %s"), *Args[0]));
				return;
			}
			if (bSet)
			{
				const FScopedTransaction Transaction(FForgeLang::Text(TEXT("Forge: 속성")));
				FString Error;
				if (!SetProperty(Target, Args[1], JoinFrom(Args, 2), Error))
				{
					Warn(Error);
					return;
				}
				if (UBlueprint* Blueprint = Cast<UBlueprint>(LoadAssetByName(Args[0])))
				{
					FBlueprintEditorUtils::MarkBlueprintAsModified(Blueprint);
				}
				FString Now;
				GetProperty(Target, Args[1], Now);
				Say(FString::Printf(TEXT("%s.%s = %s (저장: Forge.Asset.Save %s)"), *Args[0], *Args[1], *Clip(Now), *Args[0]));
				return;
			}
			// 둘째 인자가 속성 경로로 맞으면 그 값, 아니면 이름 거르기로 목록.
			FString Value;
			if (Args.Num() > 1 && GetProperty(Target, Args[1], Value))
			{
				Say(FString::Printf(TEXT("%s = %s"), *Args[1], *Value));
				return;
			}
			DumpProperties(Target, Args.Num() > 1 ? Args[1] : FString(), false);
		}
		else if (Command == TEXT("Asset.SetAll"))
		{
			if (!Need(4))
			{
				return;
			}
			// 여러 에셋에 같은 값 — 예전에는 Asset.Set을 에셋마다 한 줄씩 적은 명령 파일을 만들었다. 값을 바꿀 에셋만 고치고, 저장은 끝에 한 번에.
			const bool bDry = Args.Last().Equals(TEXT("dry"), ESearchCase::IgnoreCase);
			const int32 ValueEnd = bDry ? Args.Num() - 1 : Args.Num();
			FString NewValue;
			for (int32 i = 3; i < ValueEnd; ++i)
			{
				NewValue += (i > 3 ? TEXT(" ") : TEXT("")) + Args[i];
			}
			TArray<FAssetData> Assets;
			Registry.GetAssetsByPath(FName(*Args[0]), Assets, true);
			const FScopedTransaction Transaction(FForgeLang::Text(TEXT("Forge: 속성 한꺼번에")));
			TArray<UPackage*> Changed;
			int32 Matched = 0, Same = 0, Failed = 0;
			for (const FAssetData& Data : Assets)
			{
				if (!Data.AssetClassPath.GetAssetName().ToString().Contains(Args[1]))
				{
					continue;
				}
				++Matched;
				UObject* Asset = Data.GetAsset();
				UObject* Target = EditTargetOf(Asset);
				FString Before;
				if (!Target || !GetProperty(Target, Args[2], Before))
				{
					++Failed;
					continue;
				}
				if (bDry)
				{
					// 숫자는 적힌 꼴이 달라도(0.800000 · 0.8) 같은 값이면 안 바뀌는 것으로
					const bool bNumbers = Before.IsNumeric() && NewValue.IsNumeric();
					if (Before == NewValue || (bNumbers && FMath::IsNearlyEqual(FCString::Atod(*Before), FCString::Atod(*NewValue))))
					{
						++Same;
						continue;
					}
					Say(FString::Printf(TEXT("  %s: %s → %s"), *Data.AssetName.ToString(), *Clip(Before), *NewValue));
					continue;
				}
				FString Error;
				if (!SetProperty(Target, Args[2], NewValue, Error))
				{
					Warn(FString::Printf(TEXT("  %s: %s"), *Data.AssetName.ToString(), *Error));
					++Failed;
					continue;
				}
				FString After;
				GetProperty(Target, Args[2], After);
				if (After == Before)
				{
					++Same;
					continue;
				}
				if (UBlueprint* Blueprint = Cast<UBlueprint>(Asset))
				{
					FBlueprintEditorUtils::MarkBlueprintAsModified(Blueprint);
				}
				Changed.Add(Asset->GetOutermost());
			}
			if (!bDry && Changed.Num() > 0)
			{
				UEditorLoadingAndSavingUtils::SavePackages(Changed, false);
			}
			// 두 줄로 나눠 적는다 — 낱말을 `%s`로 끼우면 영어 표의 틀이 그 낱말 속 띄어쓰기에서 잘렸다
			if (bDry)
			{
				Say(FString::Printf(TEXT("미리보기: 맞는 에셋 %d · 바뀔 것 %d · 이미 같음 %d · 속성 없음/실패 %d"), Matched, Matched - Failed - Same, Same, Failed));
			}
			else
			{
				Say(FString::Printf(TEXT("한꺼번에: 맞는 에셋 %d · 바꿔 저장 %d · 이미 같음 %d · 속성 없음/실패 %d"), Matched, Changed.Num(), Same, Failed));
			}
		}
		else if (Command == TEXT("Asset.Save"))
		{
			if (!Need(1))
			{
				return;
			}
			if (Args[0].Equals(TEXT("dirty"), ESearchCase::IgnoreCase))
			{
				UEditorLoadingAndSavingUtils::SaveDirtyPackages(true, true);
				Say(TEXT("더러운 것 전부 저장."));
				return;
			}
			UObject* Asset = LoadAssetByName(Args[0]);
			SaveAsset(Asset);
			Say(Asset ? FString::Printf(TEXT("저장: %s"), *Asset->GetPathName()) : FString(TEXT("없음")));
		}
		else if (Command == TEXT("Asset.Refs"))
		{
			if (!Need(1))
			{
				return;
			}
			UObject* Asset = LoadAssetByName(Args[0]);
			if (!Asset)
			{
				return;
			}
			TArray<FName> Referencers, Dependencies;
			Registry.GetReferencers(Asset->GetOutermost()->GetFName(), Referencers);
			Registry.GetDependencies(Asset->GetOutermost()->GetFName(), Dependencies);
			Say(FString::Printf(TEXT("쓰는 곳 %d:"), Referencers.Num()));
			for (const FName& Name : Referencers)
			{
				Say(FString::Printf(TEXT("  ← %s"), *Name.ToString()));
			}
			Say(FString::Printf(TEXT("쓰는 것 %d:"), Dependencies.Num()));
			for (const FName& Name : Dependencies)
			{
				Say(FString::Printf(TEXT("  → %s"), *Name.ToString()));
			}
		}
		else if (Command == TEXT("Asset.Open"))
		{
			if (!Need(1))
			{
				return;
			}
			if (UObject* Asset = LoadAssetByName(Args[0]))
			{
				GEditor->GetEditorSubsystem<UAssetEditorSubsystem>()->OpenEditorForAsset(Asset);
			}
		}
		// ------------------------------------------------------------------ 블루프린트
		else if (Command == TEXT("BP.Create"))
		{
			if (!Need(2))
			{
				return;
			}
			UClass* Parent = FindClassByName(Args[0]);
			FString Folder, Name;
			if (!Parent || !SplitAssetPath(Args[1], Folder, Name) || !FKismetEditorUtilities::CanCreateBlueprintOfClass(Parent))
			{
				Warn(TEXT("부모 클래스 또는 경로가 틀렸다(블루프린트로 만들 수 없는 클래스일 수도)"));
				return;
			}
			UPackage* Package = CreatePackage(*(Folder / Name));
			UBlueprint* Blueprint = FKismetEditorUtilities::CreateBlueprint(Parent, Package, FName(*Name), BPTYPE_Normal,
				UBlueprint::StaticClass(), UBlueprintGeneratedClass::StaticClass());
			if (!Blueprint)
			{
				Warn(TEXT("만들지 못했다"));
				return;
			}
			FAssetRegistryModule::AssetCreated(Blueprint);
			SaveAsset(Blueprint);
			Say(FString::Printf(TEXT("블루프린트: %s (부모 %s)"), *Blueprint->GetPathName(), *Parent->GetName()));
		}
		else if (Command == TEXT("BP.Defaults") || Command == TEXT("BP.Set") || Command == TEXT("BP.Vars") || Command == TEXT("BP.AddVar")
			|| Command == TEXT("BP.Graphs") || Command == TEXT("BP.Nodes") || Command == TEXT("BP.NodeProps") || Command == TEXT("BP.NodeSet") || Command == TEXT("BP.Pin") || Command == TEXT("BP.AddCall")
			|| Command == TEXT("BP.AddEvent") || Command == TEXT("BP.Link") || Command == TEXT("BP.Unlink") || Command == TEXT("BP.DeleteNode")
			|| Command == TEXT("BP.Compile") || Command == TEXT("BP.Save") || Command == TEXT("BP.Open"))
		{
			if (!Need(1))
			{
				return;
			}
			UBlueprint* Blueprint = LoadBlueprint(Args[0]);
			if (!Blueprint)
			{
				Warn(FString::Printf(TEXT("블루프린트 없음: %s"), *Args[0]));
				return;
			}
			UObject* Defaults = EditTargetOf(Blueprint);
			const UEdGraphSchema_K2* K2 = GetDefault<UEdGraphSchema_K2>();

			if (Command == TEXT("BP.Defaults"))
			{
				const bool bChanged = Args.Num() > 1 && Args[1].Equals(TEXT("changed"), ESearchCase::IgnoreCase);
				const FString Filter = Args.Num() > (bChanged ? 2 : 1) ? Args[bChanged ? 2 : 1] : FString();
				if (!Filter.IsEmpty() && Filter.Contains(TEXT(".")))
				{
					FString Value;
					GetProperty(Defaults, Filter, Value);
					Say(FString::Printf(TEXT("%s = %s"), *Filter, *Value));
					return;
				}
				Say(FString::Printf(TEXT("%s 클래스 기본값%s:"), *Blueprint->GetName(), bChanged ? TEXT("(부모와 다른 것)") : TEXT("")));
				DumpProperties(Defaults, Filter, bChanged);
			}
			else if (Command == TEXT("BP.Set"))
			{
				if (!Need(3))
				{
					return;
				}
				const FScopedTransaction Transaction(FForgeLang::Text(TEXT("Forge: 클래스 기본값")));
				FString Error;
				if (!SetProperty(Defaults, Args[1], JoinFrom(Args, 2), Error))
				{
					Warn(Error);
					return;
				}
				FBlueprintEditorUtils::MarkBlueprintAsModified(Blueprint);
				FString Now;
				GetProperty(Defaults, Args[1], Now);
				Say(FString::Printf(TEXT("%s: %s = %s (저장: Forge.BP.Save %s)"), *Blueprint->GetName(), *Args[1], *Clip(Now), *Args[0]));
			}
			else if (Command == TEXT("BP.Vars"))
			{
				for (const FBPVariableDescription& Var : Blueprint->NewVariables)
				{
					FString Value;
					GetProperty(Defaults, Var.VarName.ToString(), Value);
					const UObject* SubType = Var.VarType.PinSubCategoryObject.Get();
					Say(FString::Printf(TEXT("  %-20s %s%s = %s"), *Var.VarName.ToString(), *Var.VarType.PinCategory.ToString(),
						SubType ? *(TEXT(":") + SubType->GetName()) : TEXT(""), *Clip(Value)));
				}
				Say(FString::Printf(TEXT("(%d개)"), Blueprint->NewVariables.Num()));
			}
			else if (Command == TEXT("BP.AddVar"))
			{
				if (!Need(3))
				{
					return;
				}
				bool bOk = false;
				const FEdGraphPinType Type = ParsePinType(Args[2], bOk);
				if (!bOk)
				{
					Warn(FString::Printf(TEXT("모르는 종류: %s"), *Args[2]));
					return;
				}
				if (!FBlueprintEditorUtils::AddMemberVariable(Blueprint, FName(*Args[1]), Type, JoinFrom(Args, 3)))
				{
					Warn(TEXT("변수를 못 더했다(같은 이름?)"));
					return;
				}
				TouchBlueprint(Blueprint, true);
				Say(FString::Printf(TEXT("변수: %s %s"), *Args[1], *Args[2]));
			}
			else if (Command == TEXT("BP.Graphs"))
			{
				for (UEdGraph* Graph : GetGraphs(Blueprint))
				{
					Say(FString::Printf(TEXT("  %-28s 노드 %d"), *Graph->GetName(), Graph->Nodes.Num()));
				}
			}
			else if (Command == TEXT("BP.Nodes"))
			{
				const FString GraphFilter = Args.Num() > 1 && Args[1] != TEXT("*") ? Args[1] : FString();
				const FString TextFilter = Args.Num() > 2 ? JoinFrom(Args, 2) : FString();
				int32 Index = 0, Shown = 0;
				for (UEdGraph* Graph : GetGraphs(Blueprint))
				{
					const bool bGraphOk = GraphFilter.IsEmpty() || Graph->GetName().Equals(GraphFilter, ESearchCase::IgnoreCase);
					for (UEdGraphNode* Node : Graph->Nodes)
					{
						const int32 MyIndex = Index++;
						const FString Title = Node->GetNodeTitle(ENodeTitleType::ListView).ToString();
						if (!bGraphOk || (!TextFilter.IsEmpty() && !Title.Contains(TextFilter)))
						{
							continue;
						}
						++Shown;
						// 자리(x, y)도 — 노드를 바꿔 끼울 때 새 노드를 옛 자리에 놓으려고(`BP.AddCall … x y`).
						Say(FString::Printf(TEXT("#%d %s [%s] %s @(%d,%d)"), MyIndex, *Node->NodeGuid.ToString().Left(8), *Graph->GetName(), *Title, Node->NodePosX, Node->NodePosY));
						for (const UEdGraphPin* Pin : Node->Pins)
						{
							if (!Pin || Pin->bHidden)
							{
								continue;
							}
							const bool bExec = Pin->PinType.PinCategory == UEdGraphSchema_K2::PC_Exec;
							FString Line = FString::Printf(TEXT("    %s %s"), Pin->Direction == EGPD_Input ? TEXT(">") : TEXT("<"), *Pin->PinName.ToString());
							if (!bExec)
							{
								Line += FString::Printf(TEXT(" (%s)"), *Pin->PinType.PinCategory.ToString());
							}
							if (Pin->LinkedTo.Num() > 0)
							{
								TArray<FString> Targets;
								for (const UEdGraphPin* Other : Pin->LinkedTo)
								{
									if (Other && Other->GetOwningNode())
									{
										Targets.Add(FString::Printf(TEXT("%s:%s"), *NodeId(Blueprint, Other->GetOwningNode()).Left(4).TrimEnd(), *Other->PinName.ToString()));
									}
								}
								Line += TEXT(" ↔ ") + FString::Join(Targets, TEXT(", "));
							}
							else if (Pin->Direction == EGPD_Input && !bExec)
							{
								Line += TEXT(" = ") + Clip(PinDefaultText(Pin), 80);
							}
							Say(Line);
						}
					}
				}
				Say(FString::Printf(TEXT("(노드 %d개 중 %d개)"), Index, Shown));
			}
			else if (Command == TEXT("BP.NodeProps"))
			{
				// 노드의 속성(핀이 아닌 것) — 애님 노드의 공간 · 모드(Transform (Modify) Bone의 RotationSpace 등)는 핀이 아니라
				// 노드 구조체 안에 있어 BP.Nodes로는 안 보였다. 구조체는 한 칸씩 펼친다
				if (!Need(2))
				{
					return;
				}
				UEdGraphNode* Node = FindNode(Blueprint, Args[1]);
				if (!Node)
				{
					Warn(FString::Printf(TEXT("노드(%s)가 없다"), *Args[1]));
					return;
				}
				const FString Filter = Args.Num() > 2 ? JoinFrom(Args, 2) : FString();
				TFunction<void(const UStruct*, const void*, const FString&, int32)> Dump;
				Dump = [&](const UStruct* Type, const void* Data, const FString& Prefix, int32 Depth)
				{
					for (TFieldIterator<FProperty> It(Type); It; ++It)
					{
						const FProperty* Prop = *It;
						const void* Value = Prop->ContainerPtrToValuePtr<void>(Data);
						const FString Name = Prefix + Prop->GetName();
						const FStructProperty* AsStruct = CastField<FStructProperty>(Prop);
						if (AsStruct && Depth < 2 && AsStruct->Struct->GetName().StartsWith(TEXT("AnimNode")))
						{
							Dump(AsStruct->Struct, Value, Name + TEXT("."), Depth + 1);
							continue;
						}
						if (!Filter.IsEmpty() && !Name.Contains(Filter))
						{
							continue;
						}
						FString Text;
						Prop->ExportTextItem_Direct(Text, Value, nullptr, nullptr, PPF_None);
						Say(FString::Printf(TEXT("  %s = %s"), *Name, *Clip(Text, 160)));
					}
				};
				Dump(Node->GetClass(), Node, FString(), 0);
			}
			else if (Command == TEXT("BP.NodeSet"))
			{
				// 노드 속성 쓰기 — `BP.NodeSet <bp> <노드> Node.TranslationSpace BCS_ComponentSpace`. 점으로 구조체를 건넌다
				if (!Need(4))
				{
					return;
				}
				UEdGraphNode* Node = FindNode(Blueprint, Args[1]);
				if (!Node)
				{
					Warn(FString::Printf(TEXT("노드(%s)가 없다"), *Args[1]));
					return;
				}
				TArray<FString> Path;
				Args[2].ParseIntoArray(Path, TEXT("."));
				const UStruct* Type = Node->GetClass();
				void* Data = Node;
				FProperty* Prop = nullptr;
				for (int32 i = 0; i < Path.Num(); ++i)
				{
					Prop = Type ? Type->FindPropertyByName(FName(*Path[i])) : nullptr;
					if (!Prop)
					{
						break;
					}
					Data = Prop->ContainerPtrToValuePtr<void>(Data);
					if (i + 1 < Path.Num())
					{
						const FStructProperty* AsStruct = CastField<FStructProperty>(Prop);
						Type = AsStruct ? AsStruct->Struct : nullptr;
					}
				}
				if (!Prop)
				{
					Warn(FString::Printf(TEXT("속성이 없다: %s — Forge.BP.NodeProps 로 볼 것"), *Args[2]));
					return;
				}
				const FScopedTransaction Transaction(FText::FromString(TEXT("Forge BP.NodeSet")));
				Node->Modify();
				const FString Value = JoinFrom(Args, 3);
				if (!Prop->ImportText_Direct(*Value, Data, Node, PPF_None))
				{
					Warn(FString::Printf(TEXT("값을 못 읽었다: %s"), *Value));
					return;
				}
				FPropertyChangedEvent Changed(Prop);
				Node->PostEditChangeProperty(Changed);
				TouchBlueprint(Blueprint, true);
				FString Text;
				Prop->ExportTextItem_Direct(Text, Data, nullptr, nullptr, PPF_None);
				Say(FString::Printf(TEXT("%s %s:%s = %s"), *Blueprint->GetName(), *Args[1], *Args[2], *Text));
			}
			else if (Command == TEXT("BP.Pin"))
			{
				if (!Need(4))
				{
					return;
				}
				UEdGraphNode* Node = FindNode(Blueprint, Args[1]);
				UEdGraphPin* Pin = Node ? FindPin(Node, Args[2]) : nullptr;
				FString Error;
				if (!Pin)
				{
					Warn(FString::Printf(TEXT("노드(%s) 또는 핀(%s)이 없다 — Forge.BP.Nodes 로 볼 것"), *Args[1], *Args[2]));
				}
				else if (SetPinDefault(Blueprint, Pin, JoinFrom(Args, 3), Error))
				{
					Say(FString::Printf(TEXT("%s %s:%s = %s"), *Blueprint->GetName(), *Args[1], *Pin->PinName.ToString(), *PinDefaultText(Pin)));
				}
				else
				{
					Warn(Error);
				}
			}
			else if (Command == TEXT("BP.AddCall"))
			{
				if (!Need(3))
				{
					return;
				}
				UEdGraph* Graph = FindGraph(Blueprint, Args[1]);
				FString ClassName, FunctionName = Args[2];
				Args[2].Split(TEXT("."), &ClassName, &FunctionName);
				UFunction* Function = nullptr;
				TArray<UClass*> Candidates;
				if (!ClassName.IsEmpty())
				{
					Candidates.Add(FindClassByName(ClassName));
				}
				else
				{
					Candidates = { Blueprint->SkeletonGeneratedClass, Blueprint->ParentClass, UKismetSystemLibrary::StaticClass(),
						UKismetMathLibrary::StaticClass(), UGameplayStatics::StaticClass() };
				}
				for (UClass* Candidate : Candidates)
				{
					if (Candidate && (Function = Candidate->FindFunctionByName(FName(*FunctionName))) != nullptr)
					{
						break;
					}
				}
				if (!Graph || !Function)
				{
					Warn(FString::Printf(TEXT("그래프(%s) 또는 함수(%s)를 못 찾았다"), *Args[1], *Args[2]));
					return;
				}
				const FScopedTransaction Transaction(FForgeLang::Text(TEXT("Forge: 함수 노드")));
				Graph->Modify();
				FGraphNodeCreator<UK2Node_CallFunction> Creator(*Graph);
				UK2Node_CallFunction* Node = Creator.CreateNode();
				Node->SetFromFunction(Function);
				Node->NodePosX = Args.Num() > 3 ? FCString::Atoi(*Args[3]) : 0;
				Node->NodePosY = Args.Num() > 4 ? FCString::Atoi(*Args[4]) : 0;
				Creator.Finalize();
				TouchBlueprint(Blueprint, true);
				Say(FString::Printf(TEXT("노드: %s %s"), *NodeId(Blueprint, Node), *Node->GetNodeTitle(ENodeTitleType::ListView).ToString()));
			}
			else if (Command == TEXT("BP.AddEvent"))
			{
				if (!Need(2))
				{
					return;
				}
				UEdGraph* Graph = FBlueprintEditorUtils::FindEventGraph(Blueprint);
				if (!Graph)
				{
					Warn(TEXT("이벤트 그래프가 없다"));
					return;
				}
				const FScopedTransaction Transaction(FForgeLang::Text(TEXT("Forge: 커스텀 이벤트")));
				Graph->Modify();
				FGraphNodeCreator<UK2Node_CustomEvent> Creator(*Graph);
				UK2Node_CustomEvent* Node = Creator.CreateNode();
				Node->CustomFunctionName = FName(*Args[1]);
				Creator.Finalize();
				TouchBlueprint(Blueprint, true);
				Say(FString::Printf(TEXT("이벤트: %s %s"), *NodeId(Blueprint, Node), *Args[1]));
			}
			else if (Command == TEXT("BP.Link") || Command == TEXT("BP.Unlink"))
			{
				const bool bLink = Command == TEXT("BP.Link");
				if (!Need(bLink ? 3 : 2))
				{
					return;
				}
				UEdGraphPin* A = FindNodePin(Blueprint, Args[1]);
				UEdGraphPin* B = bLink ? FindNodePin(Blueprint, Args[2]) : nullptr;
				if (!A || (bLink && !B))
				{
					return;
				}
				const FScopedTransaction Transaction(FForgeLang::Text(TEXT("Forge: 연결")));
				if (bLink)
				{
					if (!K2->TryCreateConnection(A, B))
					{
						Warn(FString::Printf(TEXT("못 이었다: %s — %s"), *K2->CanCreateConnection(A, B).Message.ToString(), *Args[1]));
						return;
					}
				}
				else
				{
					K2->BreakPinLinks(*A, true);
				}
				TouchBlueprint(Blueprint, true);
				Say(FString::Printf(TEXT("%s: %s %s %s"), bLink ? TEXT("이음") : TEXT("끊음"), *Args[1], bLink ? TEXT("→") : TEXT(""), bLink ? *Args[2] : TEXT("")));
			}
			else if (Command == TEXT("BP.DeleteNode"))
			{
				if (!Need(2))
				{
					return;
				}
				UEdGraphNode* Node = FindNode(Blueprint, Args[1]);
				if (!Node || !Node->CanUserDeleteNode())
				{
					Warn(TEXT("노드가 없거나 지울 수 없는 노드다"));
					return;
				}
				const FScopedTransaction Transaction(FForgeLang::Text(TEXT("Forge: 노드 지우기")));
				const FString Title = Node->GetNodeTitle(ENodeTitleType::ListView).ToString();
				FBlueprintEditorUtils::RemoveNode(Blueprint, Node, true);
				TouchBlueprint(Blueprint, true);
				Say(FString::Printf(TEXT("지웠다: %s"), *Title));
			}
			else if (Command == TEXT("BP.Compile"))
			{
				FKismetEditorUtilities::CompileBlueprint(Blueprint);
				Say(FString::Printf(TEXT("컴파일: %s — %s"), *Blueprint->GetName(), Blueprint->Status == BS_Error ? TEXT("오류") : TEXT("성공")));
			}
			else if (Command == TEXT("BP.Save"))
			{
				SaveAsset(Blueprint);
				Say(FString::Printf(TEXT("저장: %s"), *Blueprint->GetPathName()));
			}
			else if (Command == TEXT("BP.Open"))
			{
				GEditor->GetEditorSubsystem<UAssetEditorSubsystem>()->OpenEditorForAsset(Blueprint);
				if (Args.Num() > 1)
				{
					if (const UEdGraphNode* Node = FindNode(Blueprint, Args[1]))
					{
						FKismetEditorUtilities::BringKismetToFocusAttentionOnObject(Node);
					}
				}
			}
		}
		// ------------------------------------------------------------------ 액터 · 레벨
		else if (Command.StartsWith(TEXT("Actor.")))
		{
			UWorld* World = EditorWorld();
			UEditorActorSubsystem* Actors = GEditor ? GEditor->GetEditorSubsystem<UEditorActorSubsystem>() : nullptr;
			if (!World || !Actors)
			{
				Warn(TEXT("에디터 월드가 없다"));
				return;
			}
			if (Command == TEXT("Actor.List"))
			{
				const FString Filter = JoinFrom(Args, 0);
				int32 Count = 0;
				for (TActorIterator<AActor> It(World); It; ++It)
				{
					const FString Label = It->GetActorLabel();
					if (!Filter.IsEmpty() && !Label.Contains(Filter) && !It->GetClass()->GetName().Contains(Filter))
					{
						continue;
					}
					if (++Count <= 300)
					{
						Say(FString::Printf(TEXT("  %-28s %-28s %s"), *Label, *It->GetClass()->GetName(), *It->GetActorLocation().ToCompactString()));
					}
				}
				Say(FString::Printf(TEXT("(%d개)"), Count));
				return;
			}
			if (Command == TEXT("Actor.Spawn"))
			{
				if (!Need(4))
				{
					return;
				}
				UClass* Class = FindClassByName(Args[0]);
				if (!Class || !Class->IsChildOf(AActor::StaticClass()))
				{
					Warn(FString::Printf(TEXT("액터 클래스가 아니다: %s"), *Args[0]));
					return;
				}
				const FVector Location(FCString::Atod(*Args[1]), FCString::Atod(*Args[2]), FCString::Atod(*Args[3]));
				const FRotator Rotation(0.f, Args.Num() > 4 ? FCString::Atof(*Args[4]) : 0.f, 0.f);
				AActor* Actor = Actors->SpawnActorFromClass(Class, Location, Rotation);
				if (Actor && Args.Num() > 5)
				{
					Actor->SetActorLabel(JoinFrom(Args, 5));
				}
				Say(Actor ? FString::Printf(TEXT("놓았다: %s (%s)"), *Actor->GetActorLabel(), *Class->GetName()) : FString(TEXT("못 놓았다")));
				return;
			}
			if (!Need(1))
			{
				return;
			}
			AActor* Actor = FindActor(Args[0]);
			if (!Actor)
			{
				Warn(FString::Printf(TEXT("액터 없음: %s (Forge.Actor.List 로 이름표를 볼 것)"), *Args[0]));
				return;
			}
			if (Command == TEXT("Actor.Delete"))
			{
				Say(Actors->DestroyActor(Actor) ? FString::Printf(TEXT("지웠다: %s"), *Args[0]) : FString(TEXT("못 지웠다")));
			}
			else if (Command == TEXT("Actor.Get"))
			{
				FString Value;
				if (Args.Num() > 1 && Args[1].Contains(TEXT(".")) && GetProperty(Actor, Args[1], Value))
				{
					Say(FString::Printf(TEXT("%s = %s"), *Args[1], *Value));
					return;
				}
				DumpProperties(Actor, Args.Num() > 1 ? Args[1] : FString(), false);
			}
			else if (Command == TEXT("Actor.Set"))
			{
				if (!Need(3))
				{
					return;
				}
				const FScopedTransaction Transaction(FForgeLang::Text(TEXT("Forge: 액터 속성")));
				FString Error;
				if (!SetProperty(Actor, Args[1], JoinFrom(Args, 2), Error))
				{
					Warn(Error);
					return;
				}
				Actor->PostEditChange();
				FString Now;
				GetProperty(Actor, Args[1], Now);
				Say(FString::Printf(TEXT("%s.%s = %s"), *Args[0], *Args[1], *Clip(Now)));
			}
			else if (Command == TEXT("Actor.Move"))
			{
				if (!Need(4))
				{
					return;
				}
				const FScopedTransaction Transaction(FForgeLang::Text(TEXT("Forge: 액터 옮기기")));
				Actor->Modify();
				Actor->SetActorLocation(FVector(FCString::Atod(*Args[1]), FCString::Atod(*Args[2]), FCString::Atod(*Args[3])));
				if (Args.Num() > 4)
				{
					Actor->SetActorRotation(FRotator(0.f, FCString::Atof(*Args[4]), 0.f));
				}
				Say(FString::Printf(TEXT("옮김: %s → %s"), *Args[0], *Actor->GetActorLocation().ToCompactString()));
			}
			else if (Command == TEXT("Actor.Select"))
			{
				GEditor->SelectNone(true, true);
				GEditor->SelectActor(Actor, true, true);
			}
		}
		else if (Command == TEXT("Level.Open"))
		{
			if (Need(1))
			{
				Say(UEditorLoadingAndSavingUtils::LoadMap(Args[0]) ? FString::Printf(TEXT("열었다: %s"), *Args[0]) : FString(TEXT("못 열었다")));
			}
		}
		else if (Command == TEXT("Level.Save"))
		{
			Say(UEditorLoadingAndSavingUtils::SaveCurrentLevel() ? TEXT("레벨 저장") : TEXT("레벨을 저장하지 못했다"));
		}
		// ------------------------------------------------------------------ 수치표
		else if (Command == TEXT("Balance.Show"))
		{
			const TArray<FString> Columns = ForgeBalance::Columns();
			for (const FForgeBalanceRow& Row : ForgeBalance::CollectRows())
			{
				if (Args.Num() > 0 && !Row.Section.Contains(Args[0]))
				{
					continue;
				}
				FString Line = FString::Printf(TEXT("%-18s"), *Row.Section);
				for (const FString& Column : Columns)
				{
					FString Short = Column;
					Column.Split(TEXT("."), nullptr, &Short, ESearchCase::CaseSensitive, ESearchDir::FromEnd);
					Line += FString::Printf(TEXT(" %s=%s%s"), *Short, *ForgeBalance::EffectiveValue(Row, Column), ForgeBalance::IsOverridden(Row, Column) ? TEXT("*") : TEXT(""));
				}
				Say(Line);
			}
		}
		else if (Command == TEXT("Balance.Set"))
		{
			if (!Need(3))
			{
				return;
			}
			for (const FForgeBalanceRow& Row : ForgeBalance::CollectRows())
			{
				if (Row.Section.Equals(Args[0], ESearchCase::IgnoreCase))
				{
					ForgeBalance::SetValue(Row, Args[1], JoinFrom(Args, 2));
					return;
				}
			}
			Warn(FString::Printf(TEXT("수치표에 없는 블루프린트: %s"), *Args[0]));
		}
		else if (Command == TEXT("Balance.Bake"))
		{
			ForgeBalance::BakeIntoBlueprints();
		}
		else if (Command == TEXT("Balance.Import"))
		{
			if (!Need(1))
			{
				return;
			}
			TArray<FString> Columns;
			for (int32 i = 1; i < Args.Num(); ++i)
			{
				Columns.Add(Args[i]);
			}
			if (Columns.Num() == 0)
			{
				Columns = ForgeBalance::Columns();
			}
			for (const FForgeBalanceRow& Row : ForgeBalance::CollectRows())
			{
				if (Row.Section.Equals(Args[0], ESearchCase::IgnoreCase))
				{
					ForgeBalance::ImportFromBlueprint(Row, Columns);
					return;
				}
			}
			Warn(FString::Printf(TEXT("수치표에 없는 블루프린트: %s"), *Args[0]));
		}
		else
		{
			Warn(FString::Printf(TEXT("모르는 명령: Forge.%s (Forge.Help)"), *Command));
		}
	}

	void RunLine(const FString& InLine)
	{
		FString Line = InLine.TrimStartAndEnd();
		if (Line.IsEmpty() || Line.StartsWith(TEXT("#")) || Line.StartsWith(TEXT(";")))
		{
			return;
		}
		TArray<FString> Parts;
		Line.ParseIntoArrayWS(Parts);
		// 표에 있는 Forge 명령만 여기서 — `Forge.Shot`처럼 따로 등록한 명령은 콘솔로 넘긴다.
		if (Line.StartsWith(TEXT("Forge."), ESearchCase::IgnoreCase) && GetCommandNames().ContainsByPredicate(
			[&Parts](const FString& Name) { return Name.Equals(Parts[0].Mid(6), ESearchCase::IgnoreCase); }))
		{
			const FString Command = Parts[0].Mid(6);
			Parts.RemoveAt(0);
			Say(TEXT("> ") + Line);
			Run(Command, Parts);
			return;
		}
		// Forge 명령이 아니면 에디터 콘솔로 — WB.* · LB.* · py · 엔진 명령이 다 된다.
		// `py <상대 경로>`는 프로젝트 폴더에서 찾는다 — 엔진은 작업 폴더(Engine/Binaries/Win64)에서 찾아 `Could not load Python file`로 조용히 넘어갔다.
		FString Command = Line;
		if (Parts.Num() >= 2 && Parts[0].Equals(TEXT("py"), ESearchCase::IgnoreCase) && FPaths::IsRelative(Parts[1]))
		{
			const FString Abs = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / Parts[1]);
			if (FPaths::FileExists(Abs))
			{
				Command = TEXT("py ") + Abs + Line.Mid(Line.Find(Parts[1]) + Parts[1].Len());
			}
		}
		// 창을 찍고 꾸미는 명령은 메아리를 안 남긴다 — 찍은 사진에 그 명령 줄이 들어갔다
		if (!Command.StartsWith(TEXT("Forge.Shot")) && !Command.StartsWith(TEXT("Forge.Console")) && !Command.StartsWith(TEXT("Forge.Show")))
		{
			Say(TEXT("> ") + Command);
		}
		GEngine->Exec(EditorWorld(), *Command);
	}

	/** 스크립트 한 벌. `wait 초`에서 멈췄다가 다음 틱에 이어 간다. */
	struct FScriptRun : TSharedFromThis<FScriptRun>
	{
		TArray<FString> Lines;
		int32 Next = 0;
		double ResumeAt = 0.0;
		TFunction<void()> OnDone;
	};

	void StepScript(TSharedRef<FScriptRun> Script)
	{
		while (Script->Next < Script->Lines.Num())
		{
			FString Line = Script->Lines[Script->Next++].TrimStartAndEnd();
			// `stay`는 부탁 파일이 끝나도 에디터를 닫지 말라는 표시일 뿐이다.
			if (Line.Equals(TEXT("stay"), ESearchCase::IgnoreCase))
			{
				continue;
			}
			if (Line.StartsWith(TEXT("wait "), ESearchCase::IgnoreCase))
			{
				const double Seconds = FCString::Atod(*Line.Mid(5));
				// 로그에만 — 창(콘솔 탭 · 아래 줄)에 남기면 사진마다 "기다린다"가 찍혔다
				UE_LOG(LogForge, Display, TEXT("%s"), *FForgeLang::Tr(FString::Printf(TEXT("… %.1f초 기다린다"), Seconds)));
				FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Script](float)
				{
					StepScript(Script);
					return false;
				}), Seconds);
				return;
			}
			RunLine(Line);
		}
		if (Script->OnDone)
		{
			Script->OnDone();
		}
	}

	void RunScriptLines(const TArray<FString>& Lines)
	{
		TSharedRef<FScriptRun> Script = MakeShared<FScriptRun>();
		Script->Lines = Lines;
		StepScript(Script);
	}

	void RunScript(const TArray<FString>& Lines, TFunction<void()> OnDone)
	{
		TSharedRef<FScriptRun> Script = MakeShared<FScriptRun>();
		Script->Lines = Lines;
		Script->OnDone = MoveTemp(OnDone);
		StepScript(Script);
	}

	/** 콘솔 명령 등록(모듈이 사는 동안). */
	TArray<IConsoleObject*> Registered;

	void Register()
	{
		for (const FCommandHelp& Help : CommandTable)
		{
			const FString Command(Help.Name);
			Registered.Add(IConsoleManager::Get().RegisterConsoleCommand(*(TEXT("Forge.") + Command), *FForgeLang::Tr(Help.Usage),
				FConsoleCommandWithArgsDelegate::CreateLambda([Command](const TArray<FString>& Args) { Run(Command, Args); }), ECVF_Default));
		}
	}

	void Unregister()
	{
		for (IConsoleObject* Object : Registered)
		{
			IConsoleManager::Get().UnregisterConsoleObject(Object);
		}
		Registered.Reset();
	}
}

#undef LOCTEXT_NAMESPACE
