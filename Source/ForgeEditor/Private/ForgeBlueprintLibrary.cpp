#include "ForgeBlueprintLibrary.h"

#include "Dom/JsonObject.h"
#include "EdGraph/EdGraph.h"
#include "EdGraph/EdGraphNode.h"
#include "EdGraph/EdGraphPin.h"
#include "EdGraphSchema_K2.h"
#include "Engine/Blueprint.h"
#include "K2Node_CallFunction.h"
#include "K2Node_CustomEvent.h"
#include "K2Node_DynamicCast.h"
#include "K2Node_Event.h"
#include "K2Node_ExecutionSequence.h"
#include "K2Node_IfThenElse.h"
#include "K2Node_Self.h"
#include "K2Node_VariableGet.h"
#include "K2Node_VariableSet.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/CompilerResultsLog.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace
{
	constexpr int32 ColumnWidth = 320;
	constexpr int32 RowHeight = 180;

	UClass* ResolveClass(const FString& Name)
	{
		if (Name.IsEmpty())
		{
			return nullptr;
		}
		if (Name.StartsWith(TEXT("/")))
		{
			return LoadObject<UClass>(nullptr, *Name);
		}
		if (UClass* Found = FindFirstObject<UClass>(*Name, EFindFirstObjectOptions::NativeFirst))
		{
			return Found;
		}
		// 접두사(U · A)를 빼고 적어도 찾는다 — 블루프린트 노드 제목이 그렇게 보여서
		for (const TCHAR* Prefix : { TEXT("U"), TEXT("A") })
		{
			if (UClass* Found = FindFirstObject<UClass>(*(FString(Prefix) + Name), EFindFirstObjectOptions::NativeFirst))
			{
				return Found;
			}
		}
		return nullptr;
	}

	UEdGraphPin* FindPinLoose(UEdGraphNode* Node, const FString& Name)
	{
		if (!Node)
		{
			return nullptr;
		}
		FString Want = Name;
		if (Want.Equals(TEXT("exec"), ESearchCase::IgnoreCase) || Want.Equals(TEXT("in"), ESearchCase::IgnoreCase))
		{
			Want = UEdGraphSchema_K2::PN_Execute.ToString();
		}
		else if (Want.Equals(TEXT("out"), ESearchCase::IgnoreCase))
		{
			Want = UEdGraphSchema_K2::PN_Then.ToString();
		}
		for (UEdGraphPin* Pin : Node->Pins)
		{
			if (Pin && Pin->PinName.ToString() == Want)
			{
				return Pin;
			}
		}
		for (UEdGraphPin* Pin : Node->Pins)
		{
			if (Pin && (Pin->PinName.ToString().Equals(Want, ESearchCase::IgnoreCase) || Pin->PinFriendlyName.ToString().Equals(Want, ESearchCase::IgnoreCase)))
			{
				return Pin;
			}
		}
		return nullptr;
	}

	FString DescribePins(const UEdGraphNode* Node)
	{
		TArray<FString> Names;
		for (const UEdGraphPin* Pin : Node->Pins)
		{
			if (Pin && !Pin->bHidden)
			{
				Names.Add(Pin->PinName.ToString());
			}
		}
		return FString::Join(Names, TEXT(", "));
	}

	bool SetDefault(UEdGraphPin* Pin, const FString& Value, FString& OutError)
	{
		const UEdGraphSchema_K2* K2 = GetDefault<UEdGraphSchema_K2>();
		const FName Category = Pin->PinType.PinCategory;
		const bool bNone = Value.IsEmpty() || Value == TEXT("None");
		if (Category == UEdGraphSchema_K2::PC_Object || Category == UEdGraphSchema_K2::PC_Interface || Category == UEdGraphSchema_K2::PC_SoftObject)
		{
			UObject* Object = bNone ? nullptr : LoadObject<UObject>(nullptr, *Value);
			if (!bNone && !Object)
			{
				OutError = FString::Printf(TEXT("물체를 못 찾음 %s"), *Value);
				return false;
			}
			K2->TrySetDefaultObject(*Pin, Object, false);
			return true;
		}
		if (Category == UEdGraphSchema_K2::PC_Class || Category == UEdGraphSchema_K2::PC_SoftClass)
		{
			UClass* Class = bNone ? nullptr : ResolveClass(Value);
			if (!bNone && !Class)
			{
				OutError = FString::Printf(TEXT("클래스를 못 찾음 %s"), *Value);
				return false;
			}
			K2->TrySetDefaultObject(*Pin, Class, false);
			return true;
		}
		if (Category == UEdGraphSchema_K2::PC_Text)
		{
			K2->TrySetDefaultText(*Pin, FText::FromString(Value), false);
			return true;
		}
		const FString Invalid = K2->IsPinDefaultValid(Pin, Value, nullptr, FText::GetEmpty());
		if (!Invalid.IsEmpty())
		{
			OutError = Invalid;
			return false;
		}
		K2->TrySetDefaultValue(*Pin, Value, false);
		return true;
	}

	/** `object:/Script/Engine.ParticleSystem` · `class:/Script/Engine.CameraShakeBase` · `bool` · `int` · `float` · `name`. */
	bool MakePinType(const FString& Spec, FEdGraphPinType& Out)
	{
		FString Kind = Spec, Arg;
		Spec.Split(TEXT(":"), &Kind, &Arg);
		Out = FEdGraphPinType();
		if (Kind == TEXT("bool")) { Out.PinCategory = UEdGraphSchema_K2::PC_Boolean; return true; }
		if (Kind == TEXT("int")) { Out.PinCategory = UEdGraphSchema_K2::PC_Int; return true; }
		if (Kind == TEXT("float")) { Out.PinCategory = UEdGraphSchema_K2::PC_Real; Out.PinSubCategory = UEdGraphSchema_K2::PC_Double; return true; }
		if (Kind == TEXT("name")) { Out.PinCategory = UEdGraphSchema_K2::PC_Name; return true; }
		if (Kind == TEXT("object") || Kind == TEXT("class"))
		{
			UClass* Class = ResolveClass(Arg);
			if (!Class)
			{
				return false;
			}
			Out.PinCategory = Kind == TEXT("object") ? UEdGraphSchema_K2::PC_Object : UEdGraphSchema_K2::PC_Class;
			Out.PinSubCategoryObject = Class;
			return true;
		}
		return false;
	}
}

FString UForgeBlueprintLibrary::BuildEventGraph(UBlueprint* Blueprint, const FString& SpecJson)
{
	TArray<FString> Report;
	auto Fail = [&Report](const FString& Why)
	{
		Report.Insert(TEXT("FAIL"), 0);
		Report.Add(Why);
		return FString::Join(Report, TEXT("\n"));
	};
	if (!Blueprint)
	{
		return Fail(TEXT("블루프린트가 없다"));
	}
	TSharedPtr<FJsonObject> Spec;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(SpecJson), Spec) || !Spec.IsValid())
	{
		return Fail(TEXT("스펙 JSON을 못 읽음"));
	}
	const UEdGraphSchema_K2* K2 = GetDefault<UEdGraphSchema_K2>();
	Blueprint->Modify();

	// ---------------------------------------------------------------- 변수(그래프보다 먼저 — get · set 노드가 찾는다)
	const TArray<TSharedPtr<FJsonValue>>* Vars = nullptr;
	if (Spec->TryGetArrayField(TEXT("vars"), Vars))
	{
		for (const TSharedPtr<FJsonValue>& V : *Vars)
		{
			const TSharedPtr<FJsonObject> O = V->AsObject();
			const FName Name(*O->GetStringField(TEXT("name")));
			FString Default;
			O->TryGetStringField(TEXT("default"), Default);
			FEdGraphPinType Type;
			if (!MakePinType(O->GetStringField(TEXT("type")), Type))
			{
				Report.Add(FString::Printf(TEXT("변수 %s: 모르는 형 %s"), *Name.ToString(), *O->GetStringField(TEXT("type"))));
				continue;
			}
			const int32 Existing = FBlueprintEditorUtils::FindNewVariableIndex(Blueprint, Name);
			if (Existing == INDEX_NONE)
			{
				FBlueprintEditorUtils::AddMemberVariable(Blueprint, Name, Type, Default);
			}
			else
			{
				// 있는 변수는 형을 두고 기본값만 — 지웠다 다시 만들면 자식 블루프린트가 넣어 둔 값이 날아간다
				Blueprint->NewVariables[Existing].DefaultValue = Default;
			}
		}
	}

	// ---------------------------------------------------------------- 그래프
	FString GraphName = TEXT("EventGraph");
	Spec->TryGetStringField(TEXT("graph"), GraphName);
	UEdGraph* Graph = nullptr;
	for (UEdGraph* Page : Blueprint->UbergraphPages)
	{
		if (Page && Page->GetName() == GraphName)
		{
			Graph = Page;
		}
	}
	if (!Graph)
	{
		Graph = FBlueprintEditorUtils::CreateNewGraph(Blueprint, FName(*GraphName), UEdGraph::StaticClass(), UEdGraphSchema_K2::StaticClass());
		FBlueprintEditorUtils::AddUbergraphPage(Blueprint, Graph);
	}
	bool bClear = false;
	Spec->TryGetBoolField(TEXT("clear"), bClear);
	if (bClear)
	{
		const TArray<UEdGraphNode*> Old(Graph->Nodes);
		for (UEdGraphNode* Node : Old)
		{
			FBlueprintEditorUtils::RemoveNode(Blueprint, Node, true);
		}
	}

	UClass* SelfClass = Blueprint->SkeletonGeneratedClass ? Blueprint->SkeletonGeneratedClass.Get() : Blueprint->ParentClass.Get();
	TMap<FString, UEdGraphNode*> Nodes;
	const TArray<TSharedPtr<FJsonValue>>* NodeSpecs = nullptr;
	if (!Spec->TryGetArrayField(TEXT("nodes"), NodeSpecs))
	{
		return Fail(TEXT("nodes가 없다"));
	}
	int32 Order = 0;
	for (const TSharedPtr<FJsonValue>& V : *NodeSpecs)
	{
		const TSharedPtr<FJsonObject> O = V->AsObject();
		const FString Id = O->GetStringField(TEXT("id"));
		const FString Kind = O->GetStringField(TEXT("kind"));
		FString Name;
		O->TryGetStringField(TEXT("name"), Name);
		int32 X = (Order % 8) * ColumnWidth, Y = (Order / 8) * RowHeight;
		const TArray<TSharedPtr<FJsonValue>>* At = nullptr;
		if (O->TryGetArrayField(TEXT("at"), At) && At->Num() >= 2)
		{
			X = FMath::RoundToInt((*At)[0]->AsNumber() * ColumnWidth);
			Y = FMath::RoundToInt((*At)[1]->AsNumber() * RowHeight);
		}
		++Order;

		UEdGraphNode* Made = nullptr;
		if (Kind == TEXT("event"))
		{
			const UFunction* Function = Blueprint->ParentClass ? Blueprint->ParentClass->FindFunctionByName(FName(*Name)) : nullptr;
			if (!Function)
			{
				Report.Add(FString::Printf(TEXT("%s: 부모에 이벤트 %s가 없다"), *Id, *Name));
				continue;
			}
			FGraphNodeCreator<UK2Node_Event> Creator(*Graph);
			UK2Node_Event* Node = Creator.CreateNode(false);
			Node->EventReference.SetExternalMember(Function->GetFName(), Function->GetOwnerClass());
			Node->bOverrideFunction = true;
			Creator.Finalize();
			Made = Node;
		}
		else if (Kind == TEXT("customevent"))
		{
			FGraphNodeCreator<UK2Node_CustomEvent> Creator(*Graph);
			UK2Node_CustomEvent* Node = Creator.CreateNode(false);
			Node->CustomFunctionName = FName(*Name);
			Creator.Finalize();
			Made = Node;
		}
		else if (Kind == TEXT("call"))
		{
			FString Func = O->GetStringField(TEXT("func")), ClassName;
			FString FunctionName = Func;
			Func.Split(TEXT(":"), &ClassName, &FunctionName, ESearchCase::IgnoreCase, ESearchDir::FromEnd);
			UClass* Owner = ClassName.IsEmpty() ? SelfClass : ResolveClass(ClassName);
			const UFunction* Function = Owner ? Owner->FindFunctionByName(FName(*FunctionName)) : nullptr;
			if (!Function && ClassName.IsEmpty() && Blueprint->ParentClass)
			{
				Function = Blueprint->ParentClass->FindFunctionByName(FName(*FunctionName));
			}
			if (!Function)
			{
				Report.Add(FString::Printf(TEXT("%s: 함수 %s를 못 찾음"), *Id, *Func));
				continue;
			}
			FGraphNodeCreator<UK2Node_CallFunction> Creator(*Graph);
			UK2Node_CallFunction* Node = Creator.CreateNode(false);
			Node->SetFromFunction(Function);
			Creator.Finalize();
			Made = Node;
		}
		else if (Kind == TEXT("get") || Kind == TEXT("set"))
		{
			if (Kind == TEXT("get"))
			{
				FGraphNodeCreator<UK2Node_VariableGet> Creator(*Graph);
				UK2Node_VariableGet* Node = Creator.CreateNode(false);
				Node->VariableReference.SetSelfMember(FName(*Name));
				Creator.Finalize();
				Made = Node;
			}
			else
			{
				FGraphNodeCreator<UK2Node_VariableSet> Creator(*Graph);
				UK2Node_VariableSet* Node = Creator.CreateNode(false);
				Node->VariableReference.SetSelfMember(FName(*Name));
				Creator.Finalize();
				Made = Node;
			}
		}
		else if (Kind == TEXT("branch"))
		{
			FGraphNodeCreator<UK2Node_IfThenElse> Creator(*Graph);
			Made = Creator.CreateNode(false);
			Creator.Finalize();
		}
		else if (Kind == TEXT("sequence"))
		{
			FGraphNodeCreator<UK2Node_ExecutionSequence> Creator(*Graph);
			UK2Node_ExecutionSequence* Node = Creator.CreateNode(false);
			Creator.Finalize();
			int32 Outs = 2;
			O->TryGetNumberField(TEXT("outs"), Outs);
			for (int32 i = 2; i < Outs; ++i)
			{
				Node->AddInputPin();
			}
			Made = Node;
		}
		else if (Kind == TEXT("cast"))
		{
			UClass* Target = ResolveClass(O->GetStringField(TEXT("class")));
			if (!Target)
			{
				Report.Add(FString::Printf(TEXT("%s: 클래스 %s를 못 찾음"), *Id, *O->GetStringField(TEXT("class"))));
				continue;
			}
			bool bPure = false;
			O->TryGetBoolField(TEXT("pure"), bPure);
			FGraphNodeCreator<UK2Node_DynamicCast> Creator(*Graph);
			UK2Node_DynamicCast* Node = Creator.CreateNode(false);
			Node->TargetType = Target;
			Node->SetPurity(bPure);
			Creator.Finalize();
			Made = Node;
		}
		else if (Kind == TEXT("self"))
		{
			FGraphNodeCreator<UK2Node_Self> Creator(*Graph);
			Made = Creator.CreateNode(false);
			Creator.Finalize();
		}
		else
		{
			Report.Add(FString::Printf(TEXT("%s: 모르는 종류 %s"), *Id, *Kind));
			continue;
		}
		Made->NodePosX = X;
		Made->NodePosY = Y;
		FString Comment;
		if (O->TryGetStringField(TEXT("comment"), Comment))
		{
			Made->NodeComment = Comment;
			Made->bCommentBubbleVisible = true;
		}
		Nodes.Add(Id, Made);
	}

	auto PinOf = [&Nodes, &Report](const FString& Ref) -> UEdGraphPin*
	{
		FString Id, PinName;
		if (!Ref.TrimStartAndEnd().Split(TEXT("."), &Id, &PinName))
		{
			Report.Add(FString::Printf(TEXT("핀 이름은 노드.핀: %s"), *Ref));
			return nullptr;
		}
		UEdGraphNode* const* Node = Nodes.Find(Id);
		if (!Node)
		{
			Report.Add(FString::Printf(TEXT("노드 %s가 없다(%s)"), *Id, *Ref));
			return nullptr;
		}
		UEdGraphPin* Pin = FindPinLoose(*Node, PinName);
		if (!Pin)
		{
			Report.Add(FString::Printf(TEXT("%s에 핀 %s가 없다 — 있는 핀: %s"), *Id, *PinName, *DescribePins(*Node)));
		}
		return Pin;
	};

	// 구조체 핀 나누기(이벤트의 `Hit` → `Hit_Hit_Location` …) — 잇기 전에
	const TArray<TSharedPtr<FJsonValue>>* Splits = nullptr;
	if (Spec->TryGetArrayField(TEXT("split"), Splits))
	{
		for (const TSharedPtr<FJsonValue>& V : *Splits)
		{
			if (UEdGraphPin* Pin = PinOf(V->AsString()))
			{
				K2->SplitPin(Pin, false);
			}
		}
	}

	// 핀 기본값
	for (const TSharedPtr<FJsonValue>& V : *NodeSpecs)
	{
		const TSharedPtr<FJsonObject> O = V->AsObject();
		const TSharedPtr<FJsonObject>* Pins = nullptr;
		if (!O->TryGetObjectField(TEXT("pins"), Pins))
		{
			continue;
		}
		const FString Id = O->GetStringField(TEXT("id"));
		for (const TPair<FString, TSharedPtr<FJsonValue>>& P : (*Pins)->Values)
		{
			UEdGraphPin* Pin = PinOf(Id + TEXT(".") + P.Key);
			FString Error;
			if (Pin && !SetDefault(Pin, P.Value->AsString(), Error))
			{
				Report.Add(FString::Printf(TEXT("%s.%s = %s: %s"), *Id, *P.Key, *P.Value->AsString(), *Error));
			}
		}
	}

	// 잇기
	const TArray<TSharedPtr<FJsonValue>>* Links = nullptr;
	int32 Linked = 0;
	if (Spec->TryGetArrayField(TEXT("links"), Links))
	{
		for (const TSharedPtr<FJsonValue>& V : *Links)
		{
			FString From, To;
			if (!V->AsString().Split(TEXT("->"), &From, &To))
			{
				Report.Add(FString::Printf(TEXT("잇기는 a.핀 -> b.핀: %s"), *V->AsString()));
				continue;
			}
			UEdGraphPin* A = PinOf(From);
			UEdGraphPin* B = PinOf(To);
			if (A && B)
			{
				if (K2->TryCreateConnection(A, B))
				{
					++Linked;
				}
				else
				{
					Report.Add(FString::Printf(TEXT("못 이음 %s -> %s(%s → %s)"), *From.TrimStartAndEnd(), *To.TrimStartAndEnd(),
						*A->PinType.PinCategory.ToString(), *B->PinType.PinCategory.ToString()));
				}
			}
		}
	}

	FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
	FCompilerResultsLog Results;
	Results.SetSourcePath(Blueprint->GetPathName());
	FKismetEditorUtilities::CompileBlueprint(Blueprint, EBlueprintCompileOptions::SkipGarbageCollection, &Results);
	for (const TSharedRef<FTokenizedMessage>& Message : Results.Messages)
	{
		if (Message->GetSeverity() == EMessageSeverity::Error || Message->GetSeverity() == EMessageSeverity::Warning)
		{
			Report.Add(FString::Printf(TEXT("컴파일 %s: %s"), Message->GetSeverity() == EMessageSeverity::Error ? TEXT("오류") : TEXT("경고"),
				*Message->ToText().ToString()));
		}
	}
	const bool bOk = Blueprint->Status != BS_Error && !Report.ContainsByPredicate([](const FString& Line) { return !Line.StartsWith(TEXT("컴파일 경고")); });
	Report.Insert(FString::Printf(TEXT("%s — 노드 %d · 잇기 %d"), bOk ? TEXT("OK") : TEXT("FAIL"), Nodes.Num(), Linked), 0);
	return FString::Join(Report, TEXT("\n"));
}
