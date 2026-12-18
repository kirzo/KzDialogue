// Copyright 2026 kirzo

#include "Sequencer/KzDialogueTrackEditor.h"
#include "KzDialogueEditorStyle.h"
#include "Widgets/KzWaveformPreview.h"
#include "Widgets/SKzDialogueLinePicker.h"

#include "KzDialogueAsset.h"
#include "Sequencer/MovieSceneKzDialogueTrack.h"
#include "Sequencer/MovieSceneKzDialogueSection.h"

#include "AssetRegistry/IAssetRegistry.h"
#include "Sound/SoundBase.h"
#include "Sound/SoundWave.h"
#include "ISequencer.h"
#include "ISequencerSection.h"
#include "SequencerUtilities.h"
#include "SequencerSectionPainter.h"
#include "TimeToPixel.h"
#include "MovieScene.h"
#include "ScopedTransaction.h"

#include "Framework/Application/SlateApplication.h"
#include "Framework/MultiBox/MultiBoxBuilder.h"
#include "Styling/AppStyle.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "KzDialogueTrackEditor"

// =======================================================================================
// Track editor
// =======================================================================================

FKzDialogueTrackEditor::FKzDialogueTrackEditor(TSharedRef<ISequencer> InSequencer)
	: FMovieSceneTrackEditor(InSequencer)
{
}

TSharedRef<ISequencerTrackEditor> FKzDialogueTrackEditor::CreateTrackEditor(TSharedRef<ISequencer> InSequencer)
{
	return MakeShared<FKzDialogueTrackEditor>(InSequencer);
}

bool FKzDialogueTrackEditor::SupportsType(TSubclassOf<UMovieSceneTrack> Type) const
{
	return Type == UMovieSceneKzDialogueTrack::StaticClass();
}

void FKzDialogueTrackEditor::BuildAddTrackMenu(FMenuBuilder& MenuBuilder)
{
	MenuBuilder.AddMenuEntry(
		LOCTEXT("AddTrack", "Dialogue Track"),
		LOCTEXT("AddTrackTip", "Add a track that plays lines from a dialogue asset."),
		FSlateIcon(FKzDialogueEditorStyle::Get().GetStyleSetName(), "Kz.Dialogue.Icon"),
		FUIAction(FExecuteAction::CreateSP(this, &FKzDialogueTrackEditor::HandleAddTrackMenuEntry)));
}

void FKzDialogueTrackEditor::HandleAddTrackMenuEntry()
{
	UMovieScene* MovieScene = GetFocusedMovieScene();
	if (!MovieScene) { return; }

	const FScopedTransaction Transaction(LOCTEXT("AddTrackTrans", "Add Dialogue Track"));
	MovieScene->Modify();

	UMovieSceneKzDialogueTrack* NewTrack = MovieScene->AddTrack<UMovieSceneKzDialogueTrack>();
	if (NewTrack)
	{
		if (TSharedPtr<ISequencer> SequencerPin = GetSequencer())
		{
			SequencerPin->NotifyMovieSceneDataChanged(EMovieSceneDataChangeType::MovieSceneStructureItemAdded);
		}
	}
}

TSharedPtr<SWidget> FKzDialogueTrackEditor::BuildOutlinerEditWidget(const FGuid& ObjectBinding, UMovieSceneTrack* Track, const FBuildEditWidgetParams& Params)
{
	UMovieSceneKzDialogueTrack* DialogueTrack = Cast<UMovieSceneKzDialogueTrack>(Track);
	if (!DialogueTrack) { return SNullWidget::NullWidget; }

	// Use the same helper Sequencer's native track editors (Audio, Fade, ...) use.
	return FSequencerUtilities::MakeAddButton(
		LOCTEXT("AddLineSection", "Line"),
		FOnGetContent::CreateSP(this, &FKzDialogueTrackEditor::BuildAddSectionMenu, DialogueTrack),
		Params.NodeIsHovered,
		GetSequencer());
}

void FKzDialogueTrackEditor::BuildTrackContextMenu(FMenuBuilder& MenuBuilder, UMovieSceneTrack* Track)
{
	UMovieSceneKzDialogueTrack* DialogueTrack = Cast<UMovieSceneKzDialogueTrack>(Track);
	if (!DialogueTrack) { return; }

	MenuBuilder.AddMenuEntry(
		LOCTEXT("AddAllLines", "Add All Lines"),
		LOCTEXT("AddAllLinesTip", "Lays the asset's lines that are not on the track yet one after another from the playhead, each as long as it lasts, and stretches the playback range to fit them."),
		FSlateIcon(),
		FUIAction(
			FExecuteAction::CreateSP(this, &FKzDialogueTrackEditor::HandleAddAllLines, DialogueTrack),
			FCanExecuteAction::CreateLambda([DialogueTrack] { return IsValid(DialogueTrack->DialogueAsset); })));

	MenuBuilder.AddSubMenu(
		LOCTEXT("AddSectionSub", "Add Line Section"),
		LOCTEXT("AddSectionSubTip", "Add a section for a specific line from the asset"),
		FNewMenuDelegate::CreateLambda([this, DialogueTrack](FMenuBuilder& SubBuilder)
			{
				// Reuse the same searchable picker.
				SubBuilder.AddWidget(BuildAddSectionMenu(DialogueTrack), FText::GetEmpty(), false);
			}));
}

TSharedRef<SWidget> FKzDialogueTrackEditor::BuildAddSectionMenu(UMovieSceneKzDialogueTrack* Track)
{
	UKzDialogueAsset* Asset = Track ? Track->DialogueAsset : nullptr;
	if (!IsValid(Asset))
	{
		// No asset yet: bail with a hint instead of an empty searchable list.
		return SNew(SBox)
			.Padding(FMargin(8.f))
			[
				SNew(STextBlock).Text(LOCTEXT("NoAsset", "Set DialogueAsset on the track first."))
			];
	}

	// Collect line ids already represented as sections on this track so the picker can
	// hide them (or just gray them out, depending on filter state).
	TSet<FGuid> AlreadyUsed;
	for (UMovieSceneSection* Section : Track->GetAllSections())
	{
		if (UMovieSceneKzDialogueSection* DlgSection = Cast<UMovieSceneKzDialogueSection>(Section))
		{
			AlreadyUsed.Add(DlgSection->LineId);
		}
	}

	return SNew(SKzDialogueLinePicker)
		.Asset(Asset)
		.AlreadyUsedLineIds(AlreadyUsed)
		.OnEntryPicked(SKzDialogueLinePicker::FOnEntryPicked::CreateSP(
			this, &FKzDialogueTrackEditor::HandleAddSection, Track));
}

void FKzDialogueTrackEditor::HandleAddSection(FKzDialogueAssetReference Reference, float DefaultDurationSeconds, UMovieSceneKzDialogueTrack* Track)
{
	if (!IsValid(Track) || !Track->GetTypedOuter<UMovieScene>()) { return; }

	const FScopedTransaction Transaction(LOCTEXT("AddSectionTrans", "Add Dialogue Section"));
	Track->Modify();
	AddLineSection(Track, Reference.Id, GetPlayhead(*Track->GetTypedOuter<UMovieScene>()), DefaultDurationSeconds);

	if (TSharedPtr<ISequencer> SequencerPin = GetSequencer())
	{
		SequencerPin->NotifyMovieSceneDataChanged(EMovieSceneDataChangeType::MovieSceneStructureItemAdded);
	}
}

void FKzDialogueTrackEditor::HandleAddAllLines(UMovieSceneKzDialogueTrack* Track)
{
	UMovieScene* MovieScene = IsValid(Track) ? Track->GetTypedOuter<UMovieScene>() : nullptr;
	if (!MovieScene || !IsValid(Track->DialogueAsset)) { return; }

	TSet<FGuid> OnTrack;
	for (UMovieSceneSection* Section : Track->GetAllSections())
	{
		if (const UMovieSceneKzDialogueSection* DialogueSection = Cast<UMovieSceneKzDialogueSection>(Section))
		{
			OnTrack.Add(DialogueSection->LineId);
		}
	}

	const FScopedTransaction Transaction(LOCTEXT("AddAllLinesTrans", "Add All Dialogue Lines"));
	Track->Modify();

	FFrameNumber Start = GetPlayhead(*MovieScene);
	for (const FKzDialogueLine& Line : Track->DialogueAsset->Lines)
	{
		if (OnTrack.Contains(Line.LineId)) { continue; }

		float AudioDuration = 0.f;
		if (!Line.Audio.IsNull())
		{
			IAssetRegistry::GetChecked().GetAssetByObjectPath(Line.Audio.ToSoftObjectPath()).GetTagValue(GET_MEMBER_NAME_CHECKED(USoundBase, Duration), AudioDuration);
		}
		Start = AddLineSection(Track, Line.LineId, Start, Line.ResolveTotalDuration(AudioDuration));
	}

	const TRange<FFrameNumber> PlaybackRange = MovieScene->GetPlaybackRange();
	if (Start > PlaybackRange.GetUpperBoundValue())
	{
		MovieScene->Modify();
		MovieScene->SetPlaybackRange(TRange<FFrameNumber>(PlaybackRange.GetLowerBoundValue(), Start));
	}

	if (TSharedPtr<ISequencer> SequencerPin = GetSequencer())
	{
		SequencerPin->NotifyMovieSceneDataChanged(EMovieSceneDataChangeType::MovieSceneStructureItemAdded);
	}
}

FFrameNumber FKzDialogueTrackEditor::GetPlayhead(const UMovieScene& MovieScene) const
{
	const TSharedPtr<ISequencer> SequencerPin = GetSequencer();
	return SequencerPin.IsValid() ? SequencerPin->GetLocalTime().Time.FrameNumber : MovieScene.GetPlaybackRange().GetLowerBoundValue();
}

FFrameNumber FKzDialogueTrackEditor::AddLineSection(UMovieSceneKzDialogueTrack* Track, const FGuid& LineId, FFrameNumber Start, float Seconds)
{
	const FFrameNumber End = Start + (Seconds * Track->GetTypedOuter<UMovieScene>()->GetTickResolution()).RoundToFrame();

	UMovieSceneKzDialogueSection* Section = NewObject<UMovieSceneKzDialogueSection>(Track, NAME_None, RF_Transactional);
	Section->LineId = LineId;
	Section->SetRange(TRange<FFrameNumber>(Start, End));
	Track->AddSection(*Section);
	return End;
}

TSharedRef<ISequencerSection> FKzDialogueTrackEditor::MakeSectionInterface(UMovieSceneSection& SectionObject, UMovieSceneTrack& Track, FGuid /*ObjectBinding*/)
{
	UMovieSceneKzDialogueSection* DialogueSection = CastChecked<UMovieSceneKzDialogueSection>(&SectionObject);
	UMovieSceneKzDialogueTrack* DialogueTrack = CastChecked<UMovieSceneKzDialogueTrack>(&Track);
	return MakeShared<FKzDialogueSection>(*DialogueSection, *DialogueTrack);
}

const FSlateBrush* FKzDialogueTrackEditor::GetIconBrush() const
{
	return FKzDialogueEditorStyle::Get().GetBrush("Kz.Dialogue.Icon");
}

// =======================================================================================
// Section view
// =======================================================================================

FKzDialogueSection::FKzDialogueSection(UMovieSceneKzDialogueSection& InSection, UMovieSceneKzDialogueTrack& InTrack)
	: Section(&InSection)
	, Track(&InTrack)
{
}

UMovieSceneSection* FKzDialogueSection::GetSectionObject()
{
	return Section;
}

FText FKzDialogueSection::GetSectionTitle() const
{
	if (!Section) { return FText::GetEmpty(); }

	// An alias shows its first line, the one an editor preview plays.
	const UKzDialogueAsset* Asset = Track ? Track->DialogueAsset.Get() : nullptr;
	const FKzDialogueAlias* Alias = Asset ? Asset->FindAlias(Section->LineId) : nullptr;
	if (Alias && !Asset->FindPreviewLine(Section->LineId))
	{
		return FText::Format(LOCTEXT("EmptyAliasTitle", "[Alias] {0}"), FText::FromName(Alias->AliasName));
	}

	if (Asset)
	{
		if (const FKzDialogueLine* Line = Asset->FindPreviewLine(Section->LineId))
		{
			// Scale the truncation length to the section's duration: short sections
			// get a tight title, long sections get more text. This roughly mirrors how
			// much horizontal space the section occupies on the timeline.
			int32 MaxLen = 24; // sensible default if we can't compute duration
			if (UMovieScene* MovieScene = Section->GetTypedOuter<UMovieScene>())
			{
				const FFrameRate TickResolution = MovieScene->GetTickResolution();
				const TRange<FFrameNumber> Range = Section->GetRange();
				if (Range.HasLowerBound() && Range.HasUpperBound())
				{
					const double DurationSeconds = TickResolution.AsSeconds(FFrameTime(Range.GetUpperBoundValue() - Range.GetLowerBoundValue()));

					// ~10 chars per second feels right at default Sequencer zoom and
					// keeps short barks readable while long lines show enough text.
					constexpr float CharsPerSecond = 10.f;
					constexpr int32 MinChars = 8;
					constexpr int32 MaxChars = 120;

					MaxLen = FMath::Clamp(FMath::RoundToInt(DurationSeconds * CharsPerSecond), MinChars, MaxChars);
				}
			}

			return Alias ? FText::Format(LOCTEXT("AliasTitle", "[Alias] {0} \u00B7 {1}"), FText::FromName(Alias->AliasName), Line->GetDisplayLabel(MaxLen)) : Line->GetDisplayLabel(MaxLen);
		}
	}
	return LOCTEXT("MissingLine", "<missing line>");
}

const FKzDialogueLine* FKzDialogueSection::FindVoicedLine() const
{
	const FKzDialogueLine* Line = Section && Track && Track->DialogueAsset && !Track->bSuppressAudio ? Track->DialogueAsset->FindPreviewLine(Section->LineId) : nullptr;
	return Line && !Line->Audio.IsNull() ? Line : nullptr;
}

float FKzDialogueSection::GetSectionHeight(const UE::Sequencer::FViewDensityInfo& /*ViewDensity*/) const
{
	return FindVoicedLine() ? 48.f : 28.f;
}

void FKzDialogueSection::Tick(const FGeometry& /*AllottedGeometry*/, const FGeometry& /*ClippedGeometry*/, const double /*InCurrentTime*/, const float /*InDeltaTime*/)
{
	const FKzDialogueLine* Line = FindVoicedLine();
	const FSoftObjectPath Audio = Line ? Line->Audio.ToSoftObjectPath() : FSoftObjectPath();
	if (Audio != WaveformAudio)
	{
		WaveformAudio = Audio;
		USoundWave* Wave = Line ? Cast<USoundWave>(Line->Audio.LoadSynchronous()) : nullptr;
		Waveform = Wave ? TSharedPtr<FKzWaveformPreview>(KzBuildWaveformPreview(Wave)) : nullptr;
	}
}

int32 FKzDialogueSection::OnPaintSection(FSequencerSectionPainter& InPainter) const
{
	// A line or alias the track's asset lacks (asset swapped, entry deleted) paints red.
	const bool bMissing = !Section || !Track || !Track->DialogueAsset || (!Track->DialogueAsset->FindLine(Section->LineId) && !Track->DialogueAsset->FindAlias(Section->LineId));
	int32 LayerId = bMissing ? InPainter.PaintSectionBackground(FLinearColor(0.6f, 0.1f, 0.1f)) : InPainter.PaintSectionBackground();

	const FKzDialogueLine* Line = FindVoicedLine();
	const float PixelsPerSecond = InPainter.GetTimeConverter().SecondsDeltaToPixel(1.0);
	if (!Line || !Waveform.IsValid() || PixelsPerSecond <= UE_KINDA_SMALL_NUMBER)
	{
		return LayerId;
	}

	// The band under the title holds the stretch of the take that sounds, cut to the section and to what is on screen.
	static constexpr float BandTop = 20.f;
	static const FLinearColor WaveColor(FColor(185, 198, 242, 230));

	const FGeometry& Geometry = InPainter.SectionGeometry;
	const FVector2f Size(Geometry.GetLocalSize());
	const float AudioOffset = Line->GetAudioRequestOffset();
	const float AudioEnd = Line->AudioEndTime > 0.f ? Line->AudioEndTime : Waveform->Duration;
	const float Left = FMath::Max3(0.f, static_cast<float>(Geometry.AbsoluteToLocal(InPainter.SectionClippingRect.GetTopLeft()).X), (AudioOffset + FMath::Max(0.f, Line->AudioStartTime)) * PixelsPerSecond);
	const float Right = FMath::Min3(Size.X, static_cast<float>(Geometry.AbsoluteToLocal(InPainter.SectionClippingRect.GetBottomRight()).X), (AudioOffset + AudioEnd) * PixelsPerSecond);
	const float BandHeight = Size.Y - BandTop - 2.f;
	if (Right - Left < 1.f || BandHeight < 4.f)
	{
		return LayerId;
	}

	const FGeometry Band = Geometry.MakeChild(FVector2f(Right - Left, BandHeight), FSlateLayoutTransform(FVector2f(Left, BandTop)));
	KzPaintWaveform(*Waveform, Band, InPainter.DrawElements, ++LayerId, BandHeight * 0.5f - 1.f, Left / PixelsPerSecond - AudioOffset, 1.f / PixelsPerSecond, [](float) { return WaveColor; });
	return LayerId;
}

#undef LOCTEXT_NAMESPACE