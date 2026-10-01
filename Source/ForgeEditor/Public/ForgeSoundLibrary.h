#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "ForgeSoundLibrary.generated.h"

class UBlueprint;
class USoundCue;
class USoundWave;

/** 사운드 큐 한 층 — 이 파형들 중 하나를 무작위로, 들리는 사람과의 거리(cm)에 따라 켜고 끈다. */
USTRUCT(BlueprintType)
struct FORGEEDITOR_API FForgeSoundLayer
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Forge|Sound")
	TArray<TObjectPtr<USoundWave>> Waves;

	/** 이 거리부터 커지기 시작해 `FadeInEnd`에서 다 들린다. 둘 다 0이면 바로 곁에서부터 다 들린다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Forge|Sound")
	float FadeInStart = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Forge|Sound")
	float FadeInEnd = 0.f;

	/** 이 거리부터 작아져 `FadeOutEnd`에서 안 들린다. `FadeOutEnd`가 0이면 끝까지 들린다(감쇠만 받는다). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Forge|Sound")
	float FadeOutStart = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Forge|Sound")
	float FadeOutEnd = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Forge|Sound")
	float Volume = 1.f;
};

/**
 * **파이썬이 못 하는 사운드 큐 그래프 일**(에디터 전용). UE 5.5 파이썬은 큐의 노드를 못 만든다(`FirstNode` · `ChildNodes`가 읽기 전용,
 * `SoundCueFactoryNew.InitialSoundWaves`는 숨은 값). 그래서 큐를 통째로 여기서 다시 짠다:
 *
 *     layer = unreal.ForgeSoundLayer(); layer.waves = [w1, w2, w3]
 *     unreal.ForgeSoundLibrary.build_sound_cue(cue, [layer], 0.95, 1.05, 0.9, 1.0)
 *
 * 모양: `Modulator`(피치 · 볼륨 흔들기) → 층이 둘 이상이면 `DistanceCrossFade`(층마다 거리 범위) → 층마다 `Random`(같은 것 연달아 안 나게) → 파형.
 * 감쇠(`attenuation_settings`) · 소리 분류는 큐 속성이라 파이썬에서 넣는다.
 */
UCLASS()
class FORGEEDITOR_API UForgeSoundLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** 큐의 그래프를 비우고 층들로 다시 짠다. 파형이 하나도 없으면 아무것도 안 하고 false. */
	UFUNCTION(BlueprintCallable, Category = "Forge|Sound")
	static bool BuildSoundCue(USoundCue* Cue, const TArray<FForgeSoundLayer>& Layers, float PitchMin = 0.95f, float PitchMax = 1.05f,
		float VolumeMin = 0.9f, float VolumeMax = 1.f);

	/**
	 * **블루프린트 그래프에 박힌 소리를 비운다** — 함수 호출 노드(`PlayWorldSound` · `PlaySoundAtLocation` · `SpawnSoundAttached` …)의 소리 핀 중
	 * 기본값이 소리 에셋인 것을 None으로 하고 컴파일한다. 이어진 핀(변수에서 오는 소리)은 안 건드린다. `OnlyFunctions`를 주면 그 함수 이름의 노드만,
	 * `PathPrefix`를 주면 그 경로로 시작하는 소리만(같은 그래프의 다른 소리 — 탄착음 — 는 남긴다).
	 * 블루프린트가 내던 소리를 C++ 쪽(데이터)으로 옮길 때 — 그래프 노드를 지우면 실행 줄이 끊기므로 핀만 비운다.
	 * @return 비운 핀 수(무엇을 비웠는지는 로그에 한 줄씩)
	 */
	UFUNCTION(BlueprintCallable, Category = "Forge|Sound")
	static int32 ClearBlueprintSoundPins(UBlueprint* Blueprint, const TArray<FName>& OnlyFunctions, const FString& PathPrefix);

	/** 큐가 부를 수 있는 파형 수(검사용 — 층 · 무작위 아래 전부). */
	UFUNCTION(BlueprintCallable, Category = "Forge|Sound")
	static int32 CountSoundCueWaves(USoundCue* Cue);
};
