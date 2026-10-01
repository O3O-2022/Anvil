#include "ForgeSoundLibrary.h"

#include "EdGraph/EdGraph.h"
#include "EdGraph/EdGraphNode.h"
#include "EdGraph/EdGraphPin.h"
#include "EdGraphSchema_K2.h"
#include "Engine/Blueprint.h"
#include "K2Node_CallFunction.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Modules/ModuleManager.h"
#include "Sound/SoundBase.h"
#include "Sound/SoundCue.h"
#include "Sound/SoundNodeDistanceCrossFade.h"
#include "Sound/SoundNodeModulator.h"
#include "Sound/SoundNodeRandom.h"
#include "Sound/SoundNodeWavePlayer.h"
#include "Sound/SoundWave.h"

namespace
{
	/**
	 * 그래프 노드를 먼저 달고 아이 자리를 낸다 — 엔진의 `InsertChildNode`는 아이 자리를 낼 때 **그래프 노드에 입력 핀도 같이** 만들어서(편집기 판),
	 * 그래프 노드가 없으면 죽는다(`Cast of nullptr to SoundCueGraphNode`, 2026-10-01 — 처음엔 반대로 짰다). 엔진 팩토리(`SoundCueFactoryNew`)와 같은 순서.
	 */
	template <class T>
	T* MakeNode(USoundCue* Cue, int32 NumChildren, int32 X, int32 Y)
	{
		T* Node = Cue->ConstructSoundNode<T>(T::StaticClass(), false);
		for (int32 i = Node->ChildNodes.Num(); i < NumChildren; ++i)
		{
			Node->InsertChildNode(i);
		}
		if (Node->GraphNode)
		{
			Node->GraphNode->NodePosX = X;
			Node->GraphNode->NodePosY = Y;
		}
		return Node;
	}

	/** 층 하나 — 파형이 하나면 재생기 그대로, 여럿이면 무작위(같은 것을 연달아 안 고르게) 아래에. */
	USoundNode* MakeLayer(USoundCue* Cue, const FForgeSoundLayer& Layer, int32 X, int32& Y)
	{
		TArray<USoundWave*> Waves;
		for (USoundWave* Wave : Layer.Waves)
		{
			if (Wave)
			{
				Waves.Add(Wave);
			}
		}
		if (Waves.Num() == 0)
		{
			return nullptr;
		}
		auto Player = [Cue, X](USoundWave* Wave, int32 PY)
		{
			USoundNodeWavePlayer* Node = MakeNode<USoundNodeWavePlayer>(Cue, 0, X - 300, PY);
			Node->SetSoundWave(Wave);
			Node->bLooping = false;
			return Node;
		};
		if (Waves.Num() == 1)
		{
			USoundNode* Node = Player(Waves[0], Y);
			Y += 100;
			return Node;
		}
		USoundNodeRandom* Random = MakeNode<USoundNodeRandom>(Cue, Waves.Num(), X, Y);
		Random->bRandomizeWithoutReplacement = true;
		for (int32 i = 0; i < Waves.Num(); ++i)
		{
			Random->ChildNodes[i] = Player(Waves[i], Y);
			Random->Weights[i] = 1.f;
			Y += 100;
		}
		Y += 40;
		return Random;
	}
}

bool UForgeSoundLibrary::BuildSoundCue(USoundCue* Cue, const TArray<FForgeSoundLayer>& Layers, float PitchMin, float PitchMax, float VolumeMin, float VolumeMax)
{
	if (!Cue)
	{
		return false;
	}
	// 그래프 편집기 쪽 구현(`SetSoundCueAudioEditor`)은 AudioEditor 모듈이 올린다 — 헤드리스 파이썬에서 아직 안 떴으면 여기서 띄운다
	FModuleManager::Get().LoadModule(TEXT("AudioEditor"));
	if (!USoundCue::GetSoundCueAudioEditor().IsValid())
	{
		return false;
	}

	TArray<const FForgeSoundLayer*> Used;
	for (const FForgeSoundLayer& Layer : Layers)
	{
		for (const USoundWave* Wave : Layer.Waves)
		{
			if (Wave)
			{
				Used.Add(&Layer);
				break;
			}
		}
	}
	if (Used.Num() == 0)
	{
		return false;
	}

	Cue->Modify();
	if (!Cue->GetGraph())
	{
		Cue->CreateGraph();
	}
	Cue->ResetGraph();

	USoundNodeModulator* Modulator = MakeNode<USoundNodeModulator>(Cue, 1, -250, 0);
	Modulator->PitchMin = FMath::Min(PitchMin, PitchMax);
	Modulator->PitchMax = FMath::Max(PitchMin, PitchMax);
	Modulator->VolumeMin = FMath::Min(VolumeMin, VolumeMax);
	Modulator->VolumeMax = FMath::Max(VolumeMin, VolumeMax);
	Cue->FirstNode = Modulator;

	int32 Y = 0;
	if (Used.Num() == 1)
	{
		Modulator->ChildNodes[0] = MakeLayer(Cue, *Used[0], -550, Y);
	}
	else
	{
		USoundNodeDistanceCrossFade* Cross = MakeNode<USoundNodeDistanceCrossFade>(Cue, Used.Num(), -550, 0);
		Modulator->ChildNodes[0] = Cross;
		for (int32 i = 0; i < Used.Num(); ++i)
		{
			const FForgeSoundLayer& Layer = *Used[i];
			FDistanceDatum& D = Cross->CrossFadeInput[i];
			D.FadeInDistanceStart = Layer.FadeInStart;
			D.FadeInDistanceEnd = FMath::Max(Layer.FadeInStart, Layer.FadeInEnd);
			// 0 = 끝까지 — 엔진 노드는 범위 밖이면 소리를 끈다(0으로 두면 0cm 너머가 다 침묵)
			const bool bForever = Layer.FadeOutEnd <= 0.f;
			D.FadeOutDistanceStart = bForever ? 1.0e8f : FMath::Max(D.FadeInDistanceEnd, Layer.FadeOutStart);
			D.FadeOutDistanceEnd = bForever ? 1.1e8f : FMath::Max(D.FadeOutDistanceStart, Layer.FadeOutEnd);
			D.Volume = Layer.Volume;
			Cross->ChildNodes[i] = MakeLayer(Cue, Layer, -850, Y);
		}
	}

	Cue->LinkGraphNodesFromSoundNodes();
	Cue->PostEditChange();
	Cue->MarkPackageDirty();
	return true;
}

int32 UForgeSoundLibrary::CountSoundCueWaves(USoundCue* Cue)
{
	if (!Cue || !Cue->FirstNode)
	{
		return 0;
	}
	TArray<USoundNode*> Nodes;
	Cue->RecursiveFindAllNodes(Cue->FirstNode, Nodes);
	int32 Count = 0;
	for (const USoundNode* Node : Nodes)
	{
		const USoundNodeWavePlayer* Player = Cast<USoundNodeWavePlayer>(Node);
		Count += Player && Player->GetSoundWave() ? 1 : 0;
	}
	return Count;
}

int32 UForgeSoundLibrary::ClearBlueprintSoundPins(UBlueprint* Blueprint, const TArray<FName>& OnlyFunctions, const FString& PathPrefix)
{
	if (!Blueprint)
	{
		return 0;
	}
	const UEdGraphSchema_K2* K2 = GetDefault<UEdGraphSchema_K2>();
	TArray<UEdGraph*> Graphs;
	Blueprint->GetAllGraphs(Graphs);
	int32 Cleared = 0;
	for (UEdGraph* Graph : Graphs)
	{
		if (!Graph)
		{
			continue;
		}
		for (UEdGraphNode* Node : Graph->Nodes)
		{
			const UK2Node_CallFunction* Call = Cast<UK2Node_CallFunction>(Node);
			if (!Call)
			{
				continue;
			}
			const FName Function = Call->FunctionReference.GetMemberName();
			if (OnlyFunctions.Num() > 0 && !OnlyFunctions.Contains(Function))
			{
				continue;
			}
			for (UEdGraphPin* Pin : Node->Pins)
			{
				if (Pin && Pin->Direction == EGPD_Input && Pin->LinkedTo.Num() == 0 && Cast<USoundBase>(Pin->DefaultObject)
					&& (PathPrefix.IsEmpty() || Pin->DefaultObject->GetPathName().StartsWith(PathPrefix)))
				{
					UE_LOG(LogTemp, Display, TEXT("[Forge] %s %s.%s:%s 소리 핀 비움 (%s)"), *Blueprint->GetName(), *Graph->GetName(), *Function.ToString(),
						*Pin->PinName.ToString(), *Pin->DefaultObject->GetPathName());
					Pin->Modify();
					K2->TrySetDefaultObject(*Pin, nullptr);
					++Cleared;
				}
			}
		}
	}
	if (Cleared > 0)
	{
		FBlueprintEditorUtils::MarkBlueprintAsModified(Blueprint);
		FKismetEditorUtilities::CompileBlueprint(Blueprint);
	}
	return Cleared;
}
