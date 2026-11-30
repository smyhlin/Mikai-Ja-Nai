# Windows portable updater: literal relaunch path

Reviewed 2026-11-30 against the generated helper and TestUpdateCheck. The
follow-up belongs to [#354](https://github.com/smyhlin/Mikai-Ja-Nai/issues/354) and
[PR #357](https://github.com/smyhlin/Mikai-Ja-Nai/pull/357). No native Windows
runtime was used on this audit host.

## Independently established mismatch

The positive portable fixture uses an installation directory named
`install [portable] 'quoted'`. The generated helper checks and copies paths
literally, then calls `Start-Process -WorkingDirectory $TargetDir`.

The Microsoft documentation specifically for **Windows PowerShell 5.1** states
under `-WorkingDirectory` that the path must not contain characters interpreted
as wildcards:
https://learn.microsoft.com/en-us/powershell/module/microsoft.powershell.management/start-process?view=powershell-5.1

The public PowerShell source corroborates the mechanism:
https://github.com/PowerShell/PowerShell/blob/5fe72b3dfa98de0512497e1f4e4d8aaba99ecd59/src/Microsoft.PowerShell.Commands.Management/commands/management/Process.cs
sets `WorkingDirectory = ResolveFilePath(WorkingDirectory)` around lines
1923–1935; its local method calls `PathUtils.ResolveFilePath(path, this)`.

https://github.com/PowerShell/PowerShell/blob/5fe72b3dfa98de0512497e1f4e4d8aaba99ecd59/src/System.Management.Automation/utils/PathUtils.cs
implements that two-argument overload with `isLiteralPath = false`, uses
`GetResolvedProviderPathFromPSPath`, and reports wildcard resolution failure for
an empty result. The first public v6.0.0-alpha.9 Process.cs also uses this
nonliteral WorkingDirectory resolution. These public source versions are
corroboration, not a claim to have executed or decompiled Windows PowerShell 5.1.

Thus a valid portable installation path containing brackets can reach verified
publication and then fail its relaunch. This can explain a failure of the positive portable fixture. **The old CI
artifacts did not retain a failing Qt assertion**, so attribution to those two
runs remains unconfirmed and requires the next Windows execution.

## Minimal fix

Replace only that launch call with `System.Diagnostics.ProcessStartInfo`:

- Set the fully qualified `FileName` using `IO.Path.Combine`.
- Assign `WorkingDirectory` as the already validated literal directory.
- Explicitly keep `UseShellExecute = true`, matching the Windows Start-Process
  defaults and supporting both the finite `.cmd` fixture and the real GUI
  executable.
- Invoke `Diagnostics.Process.Start(startInfo)` without a wait. Start failures
  still throw into the existing checked rollback path; successful processes
  remain independent of the updater shell.

Primary .NET API contracts:
https://learn.microsoft.com/en-us/dotnet/api/system.diagnostics.processstartinfo.workingdirectory?view=netframework-4.8.1
https://learn.microsoft.com/en-us/dotnet/api/system.diagnostics.processstartinfo.useshellexecute?view=netframework-4.8.1
https://learn.microsoft.com/en-us/dotnet/api/system.diagnostics.process.start?view=netframework-4.8.1

## Existing regression and validation

The bracketed/quoted target is retained unchanged. The positive updater test now
includes the helper's captured output in its failing assertion, making a future
Windows failure actionable. The Windows invalid-executable rollback test remains
unchanged.

The modified C++ helper and test translation units pass Linux Qt 6.12/GCC
`-Wall -Wextra -fsyntax-only`. This validates generation/compilation, **not the
Windows process launch**. No release was created, published or installed; no
user installation was modified. Subsequent Windows CI run46337257616 at1b4a42a passed TestUpdateCheck in5.49seconds, providing runtime confirmation of this suite. That matrix still failed two unrelated player/download entries, documented in windows-ci-followup.md. The exact assertions of the two older failed runs remain unknown.
