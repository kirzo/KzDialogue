// Copyright 2026 kirzo

#include "KzAsyncPlayDialogueContent.h"
#include "Graph/KzDialogueGraph.h"
#include "KzCinematicPlayer.h"
#include "KzDialogueAsset.h"
#include "KzDialogueAsyncActions.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "LevelSequence.h"

UKzAsyncPlayDialogueContent* UKzAsyncPlayDialogueContent::PlayDialogueContent(const UObject* WorldContextObject, const FKzDialogueContent& InContent, FGameplayTag InChannel, int32 InPriority, AActor* InOwner, AActor* InInstigator)
{
	UKzAsyncPlayDialogueContent* Action = NewObject<UKzAsyncPlayDialogueContent>();
	Action->WorldContext = const_cast<UObject*>(WorldContextObject);
	Action->PlayedContent = InContent;
	Action->PlayChannel = InChannel;
	Action->PlayPriority = InPriority;
	Action->PlayOwner = InOwner;
	Action->PlayInstigator = InInstigator;
	if (WorldContextObject)
	{
		Action->RegisterWithGameInstance(WorldContextObject);
	}
	return Action;
}

void UKzAsyncPlayDialogueContent::Activate()
{
	if (bResolved)
	{
		return;
	}
	if (!WorldContext || !PlayedContent.IsSet())
	{
		Resolve(EKzDialogueContentResult::Rejected);
		return;
	}

	switch (PlayedContent.Type)
	{
	case EKzDialogueContentType::Line:
	{
		UKzAsyncPlayDialogueLine* Play = UKzAsyncPlayDialogueLine::PlayDialogueLine(WorldContext, PlayedContent.Line, PlayChannel, PlayPriority, PlayOwner.Get());
		Play->Started.AddDynamic(this, &UKzAsyncPlayDialogueContent::HandleStarted);
		Play->Finished.AddDynamic(this, &UKzAsyncPlayDialogueContent::HandleFinished);
		Play->Cancelled.AddDynamic(this, &UKzAsyncPlayDialogueContent::HandleCancelled);
		DialogueAction = Play;
		Play->Activate();
		break;
	}
	case EKzDialogueContentType::Asset:
	{
		UKzAsyncPlayDialogueAsset* Play = UKzAsyncPlayDialogueAsset::PlayDialogueAsset(WorldContext, PlayedContent.Asset, PlayChannel, PlayPriority, EKzDialogueAdvanceMode::Inherit, PlayOwner.Get());
		Play->Started.AddDynamic(this, &UKzAsyncPlayDialogueContent::HandleStarted);
		Play->Finished.AddDynamic(this, &UKzAsyncPlayDialogueContent::HandleFinished);
		Play->Cancelled.AddDynamic(this, &UKzAsyncPlayDialogueContent::HandleCancelled);
		DialogueAction = Play;
		Play->Activate();
		break;
	}
	case EKzDialogueContentType::Graph:
		PlayGraph();
		break;
	case EKzDialogueContentType::Sequence:
		PlaySequence();
		break;
	default:
		break;
	}
}

void UKzAsyncPlayDialogueContent::Stop()
{
	if (bResolved)
	{
		return;
	}

	if (GraphInstance)
	{
		// A graph reports its end after its exit animation; this one ends now.
		InterruptedState = GraphInstance->GetState();
		GraphInstance->OnEnded.RemoveAll(this);
		GraphInstance->Stop();
	}
	if (DialogueAction)
	{
		DialogueAction->Stop();
	}
	if (Cinematic)
	{
		Cinematic->OnEnded.RemoveAll(this);
		Cinematic->Stop();
	}
	Resolve(EKzDialogueContentResult::Cut);
}

void UKzAsyncPlayDialogueContent::PlayGraph()
{
	FKzDialogueGraphContext Context;
	Context.Instigator = PlayInstigator.Get();
	Context.Owner = PlayOwner.Get();
	Context.Channel = PlayChannel;
	Context.Priority = PlayPriority;

	GraphInstance = UKzDialogueGraphInstance::CreateDialogueGraph(WorldContext, PlayedContent.Graph, Context);
	if (GraphInstance)
	{
		GraphInstance->OnEnded.AddDynamic(this, &UKzAsyncPlayDialogueContent::HandleGraphEnded);
		bAccepted = (ResumeState.IsValid() && GraphInstance->Resume(ResumeState)) || GraphInstance->Start(PlayedContent.Entry);
	}
	// A start refused before playing never reports an end.
	if (!bAccepted)
	{
		Resolve(EKzDialogueContentResult::Rejected);
	}
}

void UKzAsyncPlayDialogueContent::PlaySequence()
{
	Cinematic = UKzCinematicPlayer::Create(WorldContext, PlayedContent.Sequence, PlayedContent.Enter, PlayedContent.Exit);
	if (!Cinematic)
	{
		Resolve(EKzDialogueContentResult::Rejected);
		return;
	}

	Cinematic->OnEnded.AddUObject(this, &UKzAsyncPlayDialogueContent::HandleCinematicEnded);
	Cinematic->Play();
}

void UKzAsyncPlayDialogueContent::Resolve(EKzDialogueContentResult Result, FName Exit)
{
	if (bResolved)
	{
		return;
	}
	bResolved = true;

	Ended.Broadcast(Result, Exit);
	SetReadyToDestroy();
}

void UKzAsyncPlayDialogueContent::HandleStarted(UKzDialoguePlayer* Player, const FKzDialogueLine& Line)
{
	bAccepted = true;
}

void UKzAsyncPlayDialogueContent::HandleFinished(UKzDialoguePlayer* Player, const FKzDialogueLine& Line)
{
	Resolve(EKzDialogueContentResult::Completed);
}

void UKzAsyncPlayDialogueContent::HandleCancelled(UKzDialoguePlayer* Player, const FKzDialogueLine& Line)
{
	Resolve(bAccepted ? EKzDialogueContentResult::Cut : EKzDialogueContentResult::Rejected);
}

void UKzAsyncPlayDialogueContent::HandleGraphEnded(UKzDialogueGraphInstance* Instance, FName Exit, bool bInterrupted)
{
	if (!bInterrupted)
	{
		Resolve(EKzDialogueContentResult::Completed, Exit);
		return;
	}
	InterruptedState = Instance->GetInterruptedState();
	Resolve(bAccepted ? EKzDialogueContentResult::Cut : EKzDialogueContentResult::Rejected);
}

void UKzAsyncPlayDialogueContent::HandleCinematicEnded(UKzCinematicPlayer* InCinematic, bool bCompleted)
{
	Resolve(bCompleted ? EKzDialogueContentResult::Completed : EKzDialogueContentResult::Cut);
}