// Copyright 2026 kirzo

#include "KzAsyncPlayDialogueContent.h"
#include "Graph/KzDialogueGraph.h"
#include "KzDialogueAsset.h"
#include "KzDialogueAsyncActions.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "LevelSequence.h"
#include "LevelSequenceActor.h"
#include "LevelSequencePlayer.h"
#include "TimerManager.h"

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
	UWorld* World = WorldContext->GetWorld();
	ALevelSequenceActor* Actor = nullptr;
	SequencePlayer = World ? ULevelSequencePlayer::CreateLevelSequencePlayer(World, PlayedContent.Sequence, FMovieSceneSequencePlaybackSettings(), Actor) : nullptr;
	SequenceActor = Actor;
	if (!SequencePlayer)
	{
		Resolve(EKzDialogueContentResult::Rejected);
		return;
	}

	SequencePlayer->OnFinished.AddDynamic(this, &UKzAsyncPlayDialogueContent::HandleSequenceFinished);
	SequencePlayer->Play();
}

void UKzAsyncPlayDialogueContent::StopSequence()
{
	if (SequencePlayer)
	{
		SequencePlayer->OnFinished.RemoveAll(this);
		SequencePlayer->Stop();
	}
	if (SequenceActor)
	{
		// Stop waits out an update in progress, Destroy would tear the sequence down inside it: the actor goes next tick.
		SequenceActor->GetWorldTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(SequenceActor.Get(), [Actor = SequenceActor.Get()]() { Actor->Destroy(); }));
	}
	SequencePlayer = nullptr;
	SequenceActor = nullptr;
}

void UKzAsyncPlayDialogueContent::Resolve(EKzDialogueContentResult Result, FName Exit)
{
	if (bResolved)
	{
		return;
	}
	bResolved = true;

	StopSequence();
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

void UKzAsyncPlayDialogueContent::HandleSequenceFinished()
{
	Resolve(EKzDialogueContentResult::Completed);
}