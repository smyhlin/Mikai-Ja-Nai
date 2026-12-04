#pragma once

#include "UpdateCheck.hpp"

#include <QProcessEnvironment>
#include <QStringList>

namespace mikai::backend {

// Self-contained helpers take PID, archive/image, target, relative executable
// (portable trees only), wait in seconds, and the expected package size and SHA-256. All
// replacement bytes are prepared beside the target before publication. The
// previous installation is retained in the unique sibling recovery directory.
QByteArray updateInstallerScript(InstallKind kind);

// Return the complete writable portable package root, or an empty string for
// developer builds, directory links, escaping launchers, or unsafe/shared roots.
QString portableUpdateRoot(const QString& executablePath, InstallKind kind);

#ifdef Q_OS_LINUX
inline constexpr auto kLinuxUpdateHelperFlag = "--mikai-apply-linux-update";
inline constexpr auto kLinuxUpdateProtocolFlag = "--mikai-update-protocol";
inline constexpr auto kLinuxUpdateReadyProtocol = "mikai-update-ready-v1";

// The controller runs outside the GUI and survives the original process.
// Arguments are script, original PID, package, target, optional relative
// executable for a tarball, wait in seconds, expected package size and SHA-256.
int runLinuxUpdateHelper(InstallKind kind, const QStringList& arguments,
                         const QProcessEnvironment& environment, QByteArray* diagnostics = nullptr);
void confirmLinuxUpdateStartup();
#endif

}  // namespace mikai::backend
