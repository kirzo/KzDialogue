// Copyright 2026 kirzo

#include "Graph/KzDialogueGraph.h"
#include "Graph/KzDialogueGraphNodes.h"
#include "KzDialogueAsset.h"
#include "Sequencer/MovieSceneKzDialogueTrack.h"
#include "Settings/KzDialogueSettings.h"
#include "LevelSequence.h"
#include "MovieScene.h"

#define LOCTEXT_NAMESPACE "KzDialogueGraph"

void UKzDialogueGraph::PostInitProperties()
{
	Super::PostInitProperties();

	if (!HasAnyFlags(RF_ClassDefaultObject | RF_NeedLoad) && !GraphId.IsValid())
	{
		GraphId = FGuid::NewGuid();
	}
}

#if WITH_EDITOR
void UKzDialogueGraph::PostDuplicate(bool bDuplicateForPIE)
{
	Super::PostDuplicate(bDuplicateForPIE);

	if (!bDuplicateForPIE)
	{
		GraphId = FGuid::NewGuid();
	}
}

const UScriptStruct* UKzDialogueGraph::GetNodeStruct() const
{
	return FKzDialogueGraphNode::StaticStruct();
}

void UKzDialogueGraph::GetDefaultNodes(TArray<const UScriptStruct*>& OutNodes) const
{
	OutNodes.Add(FKzDialogueGraphNode_Start::StaticStruct());
}

bool UKzDialogueGraph::MakeNodeForAsset(UObject& Asset, TInstancedStruct<FKzGraphNode>& OutNode) const
{
	if (UKzDialogueAsset* Dialogue = Cast<UKzDialogueAsset>(&Asset))
	{
		OutNode.InitializeAs<FKzDialogueGraphNode_Asset>();
		OutNode.GetMutable<FKzDialogueGraphNode_Asset>().Asset = Dialogue;
		return true;
	}

	UKzDialogueGraph* Called = Cast<UKzDialogueGraph>(&Asset);
	if (!Called || Called == this)
	{
		return false;
	}

	OutNode.InitializeAs<FKzDialogueGraphNode_SubGraph>();
	OutNode.GetMutable<FKzDialogueGraphNode_SubGraph>().Graph = Called;
	return true;
}

void UKzDialogueGraph::GetAssetsSavedWith(TArray<UObject*>& OutAssets) const
{
	// Not loaded is not changed.
	auto Add = [&OutAssets](const TSoftObjectPtr<UKzDialogueAsset>& Asset)
	{
		if (UKzDialogueAsset* Loaded = Asset.Get())
		{
			OutAssets.AddUnique(Loaded);
		}
	};

	Add(Lines);
	const FKzGraphData& Compiled = GetData();
	for (int32 Node = 0; Node < Compiled.NumNodes(); ++Node)
	{
		if (const FKzDialogueGraphNode_Line* Line = Compiled.GetNode<FKzDialogueGraphNode_Line>(Node))
		{
			Add(Line->Line.Asset);
		}
		else if (const FKzDialogueGraphNode_Choice* Choice = Compiled.GetNode<FKzDialogueGraphNode_Choice>(Node))
		{
			for (const FKzDialogueChoiceOption& Option : Choice->Options)
			{
				Add(Option.Line.Asset);
			}
		}
	}
}

void UKzDialogueGraph::ValidateGraph(const FKzGraphData& InData, TArray<FKzValidationIssue>& OutIssues) const
{
	if (InData.GetEntries().IsEmpty())
	{
		OutIssues.Add(FKzValidationIssue(EKzValidationSeverity::Error, LOCTEXT("NoEntry", "The graph has no Entry to start from."), NAME_None));
	}
	if (Lines.IsNull())
	{
		OutIssues.Add(FKzValidationIssue(EKzValidationSeverity::Warning, LOCTEXT("NoLines", "The graph has no lines asset for its nodes to pick and add lines from."), NAME_None));
	}

	TSet<FName> Entries;
	for (const FKzGraphEntry& Entry : InData.GetEntries())
	{
		bool bListed = false;
		Entries.Add(Entry.Name, &bListed);
		if (bListed)
		{
			FKzValidationIssue& Issue = OutIssues.Add_GetRef(FKzValidationIssue(EKzValidationSeverity::Error, FText::Format(LOCTEXT("DuplicateEntry", "Two entries are named {0}."), FText::FromName(Entry.Name)), NAME_None));
			Issue.ContextId = InData.GetNodeGuid(Entry.Node);
		}
	}

	const FGameplayTag DefaultChannel = UKzDialogueSettings::Get()->DefaultChannel;
	const FGameplayTag PlayChannel = Channel.IsValid() ? Channel : (DefaultChannel.IsValid() ? DefaultChannel : FGameplayTag(Kz::Tags::Dialogue::MainChannel));
	for (int32 Node = 0; Node < InData.NumNodes(); ++Node)
	{
		const FKzDialogueGraphNode_SubGraph* Sub = InData.GetNode<FKzDialogueGraphNode_SubGraph>(Node);
		if (Sub && Sub->Graph == this)
		{
			FKzValidationIssue& Issue = OutIssues.Add_GetRef(FKzValidationIssue(EKzValidationSeverity::Error, LOCTEXT("SubGraphSelf", "A Sub Graph plays this same graph; use Go To to go back to one of its entries."), NAME_None));
			Issue.ContextId = InData.GetNodeGuid(Node);
		}

		const FKzDialogueGraphNode_Sequence* Shown = InData.GetNode<FKzDialogueGraphNode_Sequence>(Node);
		const UMovieScene* MovieScene = Shown && Shown->Sequence ? Shown->Sequence->GetMovieScene() : nullptr;
		const bool bOnPlayChannel = MovieScene && MovieScene->GetTracks().ContainsByPredicate([&PlayChannel](const UMovieSceneTrack* Track)
		{
			const UMovieSceneKzDialogueTrack* Dialogue = Cast<UMovieSceneKzDialogueTrack>(Track);
			return Dialogue && Dialogue->Channel == PlayChannel;
		});
		if (bOnPlayChannel)
		{
			FKzValidationIssue& Issue = OutIssues.Add_GetRef(FKzValidationIssue(EKzValidationSeverity::Warning, FText::Format(LOCTEXT("SequenceOnPlayChannel", "{0} has a Dialogue track on {1}, the channel this graph plays on: its lines and the graph's fight over the channel."), FText::FromString(Shown->Sequence->GetName()), FText::FromName(PlayChannel.GetTagName())), NAME_None));
			Issue.ContextId = InData.GetNodeGuid(Node);
		}
	}
}
#endif

#undef LOCTEXT_NAMESPACE