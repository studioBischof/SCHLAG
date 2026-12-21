#pragma once

#include <juce_core/juce_core.h>

#include "SchlagEditorComponent.h"

namespace schlagui
{
// Renders all 30 snapshots (six voices + four pages in Dark, Mid-Dark and
// Cream/Paper) using the same naming scheme as the mockup --snapshot option.
void writeSnapshots(SchlagEditorComponent& component, const juce::String& prefix);
} // namespace schlagui
