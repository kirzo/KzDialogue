// Copyright 2026 kirzo

#include "KzDialogueContent.h"
#include "Graph/KzDialogueGraph.h"
#include "KzDialogueAsset.h"
#include "LevelSequence.h"

bool FKzDialogueContent::IsSet() const
{
	switch (Type)
	{
	case EKzDialogueContentType::Line:
		return Line.IsValid();
	case EKzDialogueContentType::Asset:
		return Asset != nullptr;
	case EKzDialogueContentType::Graph:
		return Graph != nullptr;
	case EKzDialogueContentType::Sequence:
		return Sequence != nullptr;
	default:
		return false;
	}
}