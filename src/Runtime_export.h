#pragma once

#include "imgui.h"

struct ImDrawData;

namespace ofkitty {

class Runtime;

namespace export_detail {

/// Replay ImGui draw lists into the active OF renderer (cairo during PDF export).
void replayImGuiDrawData(const ImDrawData* drawData);

} // namespace export_detail

} // namespace ofkitty
