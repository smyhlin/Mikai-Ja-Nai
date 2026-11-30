#pragma once

#include "UpdateCheck.hpp"

namespace mikai::backend {

// Self-contained helpers take PID, archive/image, target, relative executable
// (portable trees only), and an optional wait in seconds (default 30). All
// replacement bytes are prepared beside the target before publication. The
// previous installation is retained in the unique sibling recovery directory.
QByteArray updateInstallerScript(InstallKind kind);

// Return the complete writable portable package root, or an empty string for
// developer builds, directory links, escaping launchers, or unsafe/shared roots.
QString portableUpdateRoot(const QString& executablePath, InstallKind kind);

}  // namespace mikai::backend
