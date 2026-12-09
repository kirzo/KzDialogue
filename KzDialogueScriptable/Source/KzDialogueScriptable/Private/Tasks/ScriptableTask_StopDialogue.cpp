// Copyright 2026 kirzo

#include "Tasks/ScriptableTask_StopDialogue.h"
#include "KzDialogueSubsystem.h"
#include "Engine/World.h"

void UScriptableTask_StopDialogue::BeginTask()
{
	if (UKzDialogueSubsystem* Subsystem = GetWorld() ? GetWorld()->GetSubsystem<UKzDialogueSubsystem>() : nullptr)
	{
		Subsystem->EndChannel(Channel, How, MaxPriority, Owner);
	}
	Finish();
}