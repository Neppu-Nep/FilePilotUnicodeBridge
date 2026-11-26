#pragma once

#include "editor_patterns.h"
#include "renderer_patterns.h"

namespace discovery {

struct CompatibilityProfile {
    const RendererProfile& renderer;
    const editorDiscovery::EditorProfile& editor;
};

// Startup accepts a pairing only after both halves pass their checks.
inline constexpr CompatibilityProfile compatibilityProfiles[] = {
    {rendererWithMeasureStackStores, editorDiscovery::editorWithClickStackAllocation},
    {rendererWithMeasureRegisterPushes, editorDiscovery::editorWithClickR12AndR13Saves},
};

} // namespace discovery
