// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "ScriptableTasks/ScriptableTask.h"
#include "GameplayTagContainer.h"
#include "KzDialogueTypes.h"
#include "ScriptableTask_StopDialogue.generated.h"

/** Ends the dialogue on a channel and the channels under it, dropping what waits for them, and finishes at once. */
UCLASS(DisplayName = "Stop Dialogue", meta = (TaskCategory = "Dialogue"))
class KZDIALOGUESCRIPTABLE_API UScriptableTask_StopDialogue : public UScriptableTask
{
	GENERATED_BODY()

public:
	/** Empty is the default channel. */
	UPROPERTY(EditAnywhere, Category = "Dialogue", meta = (Categories = "Dialogue.Channel"))
	FGameplayTag Channel;

	UPROPERTY(EditAnywhere, Category = "Dialogue")
	EKzDialogueStopMode How = EKzDialogueStopMode::Stop;

	/** On a per speaker or per listener channel, only that actor's player. Empty ends every owner's. */
	UPROPERTY(EditAnywhere, Category = "Dialogue", AdvancedDisplay)
	TObjectPtr<AActor> Owner;

	/** Only what plays at this priority or lower, such as ambient lines and not the story. -1 ends it whatever its priority. */
	UPROPERTY(EditAnywhere, Category = "Dialogue", AdvancedDisplay, meta = (ClampMin = -1))
	int32 MaxPriority = -1;

protected:
	virtual void BeginTask() override;
};