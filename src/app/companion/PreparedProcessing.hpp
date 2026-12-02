#pragma once

namespace mikai::app {

// Installs the app-owned, worker-safe prepared admission assembler. This does
// not make a runtime stream-capable: the encoder must independently prove its
// own observation, source epoch, admission acknowledgement and output gate.
void installCompanionPreparedProcessingResolver();

} // namespace mikai::app
