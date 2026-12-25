// Copyright 2026 kirzo

#include "Graph/KzDialogueGraphNodes.h"
#include "Graph/KzDialogueGraph.h"
#include "KzDialogueAsset.h"
#include "LevelSequence.h"
#include "MovieScene.h"

#define LOCTEXT_NAMESPACE "KzDialogueGraphNodes"

const FName FKzDialogueGraphNode_Entry::DefaultName(TEXT("Start"));
const FName FKzDialogueGraphNode_Choice::TimeoutOutput(TEXT("Timeout"));
const FName FKzDialogueGraphNode_Branch::ElseOutput(TEXT("Else"));

void FKzDialogueGraphNode_Sequence::PostSerialize(const FArchive& Ar)
{
#if WITH_EDITORONLY_DATA
	auto TakeOldFade = [](float& OldSeconds, FKzCinematicTransition& Transition)
	{
		if (OldSeconds > 0.0f)
		{
			Transition = FKzCinematicTransition(EKzCinematicTransitionType::Fade, OldSeconds);
			OldSeconds = 0.0f;
		}
	};
	if (Ar.IsLoading())
	{
		TakeOldFade(FadeIn_DEPRECATED, Enter);
		TakeOldFade(FadeOut_DEPRECATED, Exit);
	}
#endif
}

#if WITH_EDITOR
namespace
{
	// Dark enough for a white title. Branch takes the engine's bool color: it is a condition.
	FLinearColor FlowColor() { return FLinearColor(FColor(0x1E, 0x66, 0x70)); }
	FLinearColor LineColor() { return FLinearColor(FColor(0x24, 0x52, 0x7A)); }
	FLinearColor ChoiceColor() { return FLinearColor(FColor(0x5B, 0x2F, 0x7A)); }
	FLinearColor BranchColor() { return FLinearColor(0.3f, 0.0f, 0.0f); }
	FLinearColor RandomColor() { return FLinearColor(FColor(0x8A, 0x5A, 0x0F)); }
	FLinearColor GameplayColor() { return FLinearColor(FColor(0x2D, 0x6A, 0x3E)); }
	FLinearColor SubGraphColor() { return FLinearColor(FColor(0x7A, 0x2E, 0x5C)); }
	FLinearColor SequenceColor() { return FLinearColor(FColor(0x7A, 0x3B, 0x1F)); }

	/** Registered by FKzDialogueEditorStyle in the editor module. */
	FSlateIcon NodeIcon(const TCHAR* Node) { return FSlateIcon(TEXT("KzDialogueEditorStyle"), *FString::Printf(TEXT("Kz.Dialogue.Node.%s"), Node)); }

	/** Gives every entry a valid id of its own, so a new or duplicated entry gets its own output. */
	template<typename T>
	void EnsureUniqueIds(TArray<T>& Entries)
	{
		TSet<FGuid> Seen;
		for (T& Entry : Entries)
		{
			bool bSeen = false;
			Seen.Add(Entry.Id, &bSeen);
			if (!Entry.Id.IsValid() || bSeen)
			{
				Entry.Id = FGuid::NewGuid();
				Seen.Add(Entry.Id);
			}
		}
	}

	/** The text a line or alias reference shows in the editor; empty when it resolves to nothing. */
	FText GetRefText(const FKzDialogueLineRef& Ref)
	{
		const UKzDialogueAsset* Asset = Ref.Asset.LoadSynchronous();
		if (!Asset)
		{
			return FText::GetEmpty();
		}
		if (const FKzDialogueLine* Line = Asset->FindLine(Ref.LineId))
		{
			return Line->Text;
		}
		const FKzDialogueAlias* Alias = Asset->FindAlias(Ref.LineId);
		return Alias ? Alias->GetDisplayLabel() : FText::GetEmpty();
	}

	void ValidateRef(const FKzDialogueLineRef& Ref, const FText& What, TArray<FKzValidationIssue>& OutIssues)
	{
		if (!Ref.IsValid())
		{
			OutIssues.Add(FKzValidationIssue(EKzValidationSeverity::Error, FText::Format(LOCTEXT("NoLine", "{0} has no line."), What), NAME_None));
		}
		else if (GetRefText(Ref).IsEmpty())
		{
			OutIssues.Add(FKzValidationIssue(EKzValidationSeverity::Error, FText::Format(LOCTEXT("MissingLine", "{0} points to a line or alias that no longer exists."), What), NAME_None));
		}
	}
}

FText FKzDialogueGraphNode_Entry::GetSubtitle() const
{
	return FText::FromName(Name);
}

FLinearColor FKzDialogueGraphNode_Entry::GetColor() const
{
	return FlowColor();
}

FSlateIcon FKzDialogueGraphNode_Entry::GetIcon() const
{
	return NodeIcon(TEXT("Entry"));
}

void FKzDialogueGraphNode_Entry::Validate(TArray<FKzValidationIssue>& OutIssues) const
{
	if (Name.IsNone())
	{
		OutIssues.Add(FKzValidationIssue(EKzValidationSeverity::Error, LOCTEXT("EntryNoName", "The entry needs a name to be started by."), NAME_None));
	}
}

FLinearColor FKzDialogueGraphNode_Line::GetColor() const
{
	return LineColor();
}

FSlateIcon FKzDialogueGraphNode_Line::GetIcon() const
{
	return NodeIcon(TEXT("Line"));
}

void FKzDialogueGraphNode_Line::GetSearchTexts(TArray<FText>& OutTexts) const
{
	OutTexts.Add(GetRefText(Line));
}

void FKzDialogueGraphNode_Line::Validate(TArray<FKzValidationIssue>& OutIssues) const
{
	ValidateRef(Line, LOCTEXT("TheLine", "The node"), OutIssues);
}

FText FKzDialogueGraphNode_Asset::GetSubtitle() const
{
	return Asset ? FText::Format(LOCTEXT("AssetLines", "{0}, {1} {1}|plural(one=line,other=lines)"), FText::FromString(Asset->GetName()), Asset->Lines.Num()) : FText::GetEmpty();
}

FLinearColor FKzDialogueGraphNode_Asset::GetColor() const
{
	return LineColor();
}

FSlateIcon FKzDialogueGraphNode_Asset::GetIcon() const
{
	return NodeIcon(TEXT("Asset"));
}

void FKzDialogueGraphNode_Asset::GetSearchTexts(TArray<FText>& OutTexts) const
{
	if (Asset)
	{
		OutTexts.Add(FText::FromString(Asset->GetName()));
		for (const FKzDialogueLine& Each : Asset->Lines)
		{
			OutTexts.Add(Each.Text);
		}
	}
}

void FKzDialogueGraphNode_Asset::Validate(TArray<FKzValidationIssue>& OutIssues) const
{
	if (!Asset)
	{
		OutIssues.Add(FKzValidationIssue(EKzValidationSeverity::Error, LOCTEXT("NoAsset", "The Dialogue Asset node has no asset to play."), NAME_None));
	}
	else if (Asset->Lines.IsEmpty())
	{
		OutIssues.Add(FKzValidationIssue(EKzValidationSeverity::Warning, FText::Format(LOCTEXT("EmptyAsset", "{0} has no lines: the node goes straight on."), FText::FromString(Asset->GetName())), NAME_None));
	}
}

void FKzDialogueGraphNode_Choice::GetOutputPins(const UKzGraph& Graph, TArray<FKzGraphPinDesc>& OutPins) const
{
	for (int32 Index = 0; Index < Options.Num(); ++Index)
	{
		OutPins.Add({ GetOptionOutput(Options[Index]), FText::AsNumber(Index + 1), NAME_None, GetRefText(Options[Index].Line) });
	}
	if (TimeLimit > 0.0f)
	{
		OutPins.Add({ TimeoutOutput, LOCTEXT("Timeout", "Timeout"), NAME_None, LOCTEXT("TimeoutTip", "Where the dialogue goes when no option was chosen in time.") });
	}
}

FLinearColor FKzDialogueGraphNode_Choice::GetColor() const
{
	return ChoiceColor();
}

FSlateIcon FKzDialogueGraphNode_Choice::GetIcon() const
{
	return NodeIcon(TEXT("Choice"));
}

void FKzDialogueGraphNode_Choice::GetSearchTexts(TArray<FText>& OutTexts) const
{
	for (const FKzDialogueChoiceOption& Option : Options)
	{
		OutTexts.Add(GetRefText(Option.Line));
	}
}

void FKzDialogueGraphNode_Choice::Validate(TArray<FKzValidationIssue>& OutIssues) const
{
	if (Options.IsEmpty())
	{
		OutIssues.Add(FKzValidationIssue(EKzValidationSeverity::Error, LOCTEXT("NoOptions", "The choice has no options."), NAME_None));
	}
	for (int32 Index = 0; Index < Options.Num(); ++Index)
	{
		ValidateRef(Options[Index].Line, FText::Format(LOCTEXT("OptionN", "Option {0}"), Index + 1), OutIssues);
	}
	if (Options.FilterByPredicate([](const FKzDialogueChoiceOption& Option) { return Option.bDefault; }).Num() > 1)
	{
		OutIssues.Add(FKzValidationIssue(EKzValidationSeverity::Warning, LOCTEXT("SeveralDefaults", "More than one option is marked Default: the first available one is marked."), NAME_None));
	}
}

void FKzDialogueGraphNode_Choice::PostEditChange()
{
	EnsureUniqueIds(Options);
}

void FKzDialogueGraphNode_Branch::GetOutputPins(const UKzGraph& Graph, TArray<FKzGraphPinDesc>& OutPins) const
{
	for (int32 Index = 0; Index < Branches.Num(); ++Index)
	{
		const FKzDialogueBranch& Branch = Branches[Index];
		OutPins.Add({ GetBranchOutput(Branch), Branch.Label.IsNone() ? FText::AsNumber(Index + 1) : FText::FromName(Branch.Label), NAME_None, LOCTEXT("BranchTip", "Taken when this branch's condition holds and no branch before it does.") });
	}
	OutPins.Add({ ElseOutput, LOCTEXT("Else", "Else"), NAME_None, LOCTEXT("ElseTip", "Taken when no branch holds.") });
}

FLinearColor FKzDialogueGraphNode_Branch::GetColor() const
{
	return BranchColor();
}

FSlateIcon FKzDialogueGraphNode_Branch::GetIcon() const
{
	return NodeIcon(TEXT("Branch"));
}

void FKzDialogueGraphNode_Branch::Validate(TArray<FKzValidationIssue>& OutIssues) const
{
	if (Branches.IsEmpty())
	{
		OutIssues.Add(FKzValidationIssue(EKzValidationSeverity::Warning, LOCTEXT("NoBranches", "The branch has no conditions: it always goes through Else."), NAME_None));
	}
}

void FKzDialogueGraphNode_Branch::PostEditChange()
{
	EnsureUniqueIds(Branches);
}

void FKzDialogueGraphNode_Random::GetOutputPins(const UKzGraph& Graph, TArray<FKzGraphPinDesc>& OutPins) const
{
	for (int32 Index = 0; Index < Outputs.Num(); ++Index)
	{
		OutPins.Add({ GetOutput(Outputs[Index]), FText::AsNumber(Index + 1), NAME_None, FText::Format(LOCTEXT("WeightTip", "Weight {0}"), FText::AsNumber(Outputs[Index].Weight)) });
	}
}

FLinearColor FKzDialogueGraphNode_Random::GetColor() const
{
	return RandomColor();
}

FSlateIcon FKzDialogueGraphNode_Random::GetIcon() const
{
	return NodeIcon(TEXT("Random"));
}

void FKzDialogueGraphNode_Random::Validate(TArray<FKzValidationIssue>& OutIssues) const
{
	float Total = 0.0f;
	for (const FKzDialogueRandomOutput& Output : Outputs)
	{
		Total += Output.Weight;
	}
	if (Total <= 0.0f)
	{
		OutIssues.Add(FKzValidationIssue(EKzValidationSeverity::Error, LOCTEXT("NoWeight", "The random node needs at least one output with weight."), NAME_None));
	}
}

void FKzDialogueGraphNode_Random::PostEditChange()
{
	EnsureUniqueIds(Outputs);
}

FText FKzDialogueGraphNode_Event::GetSubtitle() const
{
	return FText::FromName(Event.GetTagName());
}

FLinearColor FKzDialogueGraphNode_Event::GetColor() const
{
	return GameplayColor();
}

FSlateIcon FKzDialogueGraphNode_Event::GetIcon() const
{
	return NodeIcon(TEXT("Event"));
}

void FKzDialogueGraphNode_Event::Validate(TArray<FKzValidationIssue>& OutIssues) const
{
	if (!Event.IsValid())
	{
		OutIssues.Add(FKzValidationIssue(EKzValidationSeverity::Error, LOCTEXT("NoEvent", "The event has no tag."), NAME_None));
	}
}

FLinearColor FKzDialogueGraphNode_Action::GetColor() const
{
	return GameplayColor();
}

FSlateIcon FKzDialogueGraphNode_Action::GetIcon() const
{
	return NodeIcon(TEXT("Action"));
}

FText FKzDialogueGraphNode_Wait::GetSubtitle() const
{
	if (Seconds > 0.0f)
	{
		return FText::Format(LOCTEXT("WaitSeconds", "{0} s"), FText::AsNumber(Seconds));
	}
	return ContinueTag.IsValid() ? FText::Format(LOCTEXT("WaitTag", "Until Continue {0}"), FText::FromName(ContinueTag.GetTagName())) : LOCTEXT("WaitContinue", "Until Continue");
}

FLinearColor FKzDialogueGraphNode_Wait::GetColor() const
{
	return FlowColor();
}

FSlateIcon FKzDialogueGraphNode_Wait::GetIcon() const
{
	return NodeIcon(TEXT("Wait"));
}

void FKzDialogueGraphNode_Sequence::OnCreated()
{
	Enter.Type = EKzCinematicTransitionType::Blend;
	Exit.Type = EKzCinematicTransitionType::Blend;
}

FText FKzDialogueGraphNode_Sequence::GetSubtitle() const
{
	if (!Sequence)
	{
		return FText::GetEmpty();
	}
	FText Text = FText::FromString(Sequence->GetName());
	if (Mode == EKzDialogueSequenceMode::Background)
	{
		Text = FText::Format(bLoop ? LOCTEXT("SequenceLoop", "{0}, looping behind") : LOCTEXT("SequenceBehind", "{0}, behind"), Text);
	}
	return bOverShown ? FText::Format(LOCTEXT("SequenceOver", "{0}, over the shown one"), Text) : Text;
}

FLinearColor FKzDialogueGraphNode_Sequence::GetColor() const
{
	return SequenceColor();
}

FSlateIcon FKzDialogueGraphNode_Sequence::GetIcon() const
{
	return NodeIcon(TEXT("Sequence"));
}

void FKzDialogueGraphNode_Sequence::Validate(TArray<FKzValidationIssue>& OutIssues) const
{
	const UMovieScene* MovieScene = Sequence ? Sequence->GetMovieScene() : nullptr;
	if (!MovieScene)
	{
		OutIssues.Add(FKzValidationIssue(EKzValidationSeverity::Error, LOCTEXT("NoSequence", "The sequence node has no sequence to play."), NAME_None));
		return;
	}

	auto CheckMarker = [&](const FString& Marker)
	{
		if (MovieScene->FindMarkedFrameByLabel(Marker) == INDEX_NONE)
		{
			OutIssues.Add(FKzValidationIssue(EKzValidationSeverity::Error, FText::Format(LOCTEXT("NoMarker", "{0} has no marked frame named '{1}'."), FText::FromString(Sequence->GetName()), FText::FromString(Marker)), NAME_None));
		}
	};
	if (Start == EKzDialogueSequenceStart::Marker)
	{
		CheckMarker(StartMarker);
	}
	if (!EndMarker.IsEmpty())
	{
		CheckMarker(EndMarker);
	}

	if (bOverShown && MovieScene->GetCameraCutTrack())
	{
		OutIssues.Add(FKzValidationIssue(EKzValidationSeverity::Warning, FText::Format(LOCTEXT("OverShownCamera", "{0} plays over the shown sequence but has its own Camera Cuts: the two fight over the camera."), FText::FromString(Sequence->GetName())), NAME_None));
	}
}

void FKzDialogueGraphNode_SubGraph::GetOutputPins(const UKzGraph& Owner, TArray<FKzGraphPinDesc>& OutPins) const
{
	FKzDialogueGraphStep::GetOutputPins(Owner, OutPins);
	if (!Graph)
	{
		return;
	}

	// One output per named Exit the sub graph's last compile has.
	const FKzGraphData& Data = Graph->GetData();
	for (int32 Index = 0; Index < Data.NumNodes(); ++Index)
	{
		const FKzDialogueGraphNode_Exit* Exit = Data.GetNode<FKzDialogueGraphNode_Exit>(Index);
		if (Exit && !Exit->Name.IsNone() && !OutPins.ContainsByPredicate([Exit](const FKzGraphPinDesc& Pin) { return Pin.Name == Exit->Name; }))
		{
			OutPins.Add({ Exit->Name, FText::FromName(Exit->Name), NAME_None, FText::Format(LOCTEXT("SubExitTip", "Taken when the sub graph ends through its Exit {0}."), FText::FromName(Exit->Name)) });
		}
	}
}

FText FKzDialogueGraphNode_SubGraph::GetSubtitle() const
{
	return Graph ? FText::FromString(Graph->GetName()) : FText::GetEmpty();
}

FLinearColor FKzDialogueGraphNode_SubGraph::GetColor() const
{
	return SubGraphColor();
}

FSlateIcon FKzDialogueGraphNode_SubGraph::GetIcon() const
{
	return NodeIcon(TEXT("SubGraph"));
}

void FKzDialogueGraphNode_SubGraph::Validate(TArray<FKzValidationIssue>& OutIssues) const
{
	if (!Graph)
	{
		OutIssues.Add(FKzValidationIssue(EKzValidationSeverity::Error, LOCTEXT("NoSubGraph", "The sub graph has no graph to play."), NAME_None));
	}
	else if (Graph->GetData().FindEntry(Entry.Name) == INDEX_NONE)
	{
		OutIssues.Add(FKzValidationIssue(EKzValidationSeverity::Error, FText::Format(LOCTEXT("NoSubEntry", "{0} has no entry named {1}."), FText::FromString(Graph->GetName()), FText::FromName(Entry.Name)), NAME_None));
	}
}

FText FKzDialogueGraphNode_Exit::GetSubtitle() const
{
	return Name.IsNone() ? FText::GetEmpty() : FText::FromName(Name);
}

FLinearColor FKzDialogueGraphNode_Exit::GetColor() const
{
	return FlowColor();
}

FSlateIcon FKzDialogueGraphNode_Exit::GetIcon() const
{
	return NodeIcon(TEXT("Exit"));
}
#endif

#undef LOCTEXT_NAMESPACE