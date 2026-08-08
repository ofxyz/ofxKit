#pragma once

// ============================================================================
// OfKittyDrawCapture — renderer-style capture for Edit Mode
// ============================================================================
// Wrap ofDrawRectangle / ofPath::draw calls between ofkitty::begin() and
// ofkitty::end() to mirror draws into runtime().registry() as ECS entities.
// All draws still forward to the underlying GL renderer.
//
// v1: rectangle + path only. Other ofDraw* calls pass through unchanged.
// ============================================================================

namespace ofkitty {

void begin();
void end();

} // namespace ofkitty
