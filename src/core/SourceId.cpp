/*
    MultiScoper - Source identity
*/

#include "core/SourceId.h"

namespace multiscoper
{

SourceId SourceId::generate() { return SourceId{juce::Uuid().toString()}; }

} // namespace multiscoper
