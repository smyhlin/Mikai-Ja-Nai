# Hosted Windows follow-up and subsequent local integration

[Hosted run 46337257616](https://github.com/smyhlin/Mikai-Ja-Nai/actions/runs/46337257616) executed source 1b4a42a. Linux completed successfully with **82/82 CTest entries**. Windows completed with **81/83**: TestPlaybackControls and TestDownloads failed. TestUpdateCheck passed in 5.49 seconds, providing actual Windows confirmation of the literal-path helper follow-up. The failed run remains a failed matrix; its compiled Windows artifact is not presented as a validated package.

## Windows sidecar fixture path representation

All four failing player rows were traced to exact path comparisons. Local drops pass through QUrl::toLocalFile(), which produces Qt separators on Windows. fixtureClip() supplies native separators. The Windows log explicitly showed an actual D:/ path versus expected D:\ path in the retirement rows, and showed successful external Audio and Subtitle additions in the mixed-drop rows before the combined predicate timed out.

The test oracle now uses QDir::fromNativeSeparators for the expected dropped source. The native-form input to the drop remains. The retirement fixture's initial source is also normalized, so its same-source row really reopens an identical source string on Windows. Exact source equality, source-epoch transition, loaded count, real external tracks and queue-retirement assertions remain. No production queue behavior was changed. Workstream commit: 864c718656b4c327ee652afe2a13234a85c13b45.

## Download error classification

# Download deadline classification follow-up

## Observed failure

Windows CI run 46337257616 at repository commit `1b4a42a` failed the unchanged
`TestDownloads::anOverallDeadlineStopsATricklingDownload` assertion because the
reason was `GET http://127.0.0.1:<port><redacted> failed: Operation canceled`
instead of a timeout. The same CI run passed `TestUpdateCheck` in 5.49 seconds,
confirming the preceding literal Windows relaunch fix separately.

## Trace and fix

`downloadToFile` creates a fresh `QNetworkAccessManager` and does not set Qt's
request/manager transfer timeout. It owns a 60-second idle timer and an optional
overall timer. The idle timer already recorded its cause before calling
`QNetworkReply::abort`; the overall timer did not. The original final
classification depended only on a separate `QDeadlineTimer::hasExpired()`
read after the aborted reply finished.

Qt 6.12 source shows that the public `abort()` path sets
`OperationCanceledError`, emits its error and finished signals, and can therefore
return through the nested loop immediately. Qt's own transfer-timeout handler
uses `TimeoutError` instead. The Windows event dispatcher schedules precise
QTimers with a millisecond multimedia timer and delivers timer events;
QDeadlineTimer independently compares `std::chrono::steady_clock` values.
The observed CI log did not measure their exact relative timestamps, so this
report does not claim a quantified Windows clock defect. The application bug is
that it discarded the cause of its own abort and tried to reconstruct it from
another timing observation.

Commit `4061697c11f9779847dd6e8d4f464b22c316acee` sets a local
`deadlineTimedOut` flag before aborting and uses that flag OR the existing
expired-deadline check for timeout classification. Explicit cancellation still
wins, including cancellation requested by the terminal progress callback.
Timeout duration, precise timer type, idle limit, download pins, redirect
policy, flush/close and owned partial cleanup are unchanged. No exception text
or translated string was added.

## Regression and proof

- The original 80 ms trickling-response test, including its timeout-text,
  early-return and empty-output assertions, is unchanged.
- A new quiet-loopback test reaches the overall abort, requests shared-scope
  cancellation from terminal progress, and checks cancellation precedence,
  one terminal progress call, bounded return and absence of published/partial
  files.
- Both changed translation units compile with Qt 6.12.0, GCC 16.2.1,
  C++20, `-Wall -Wextra` and Qt deprecations disabled through 6.12.
- The focused complete TestDownloads suite ran through the production
  disposable launcher: **31 passed, 0 failed, 1 existing opt-in network skip;
  launcher exit 0; Qt test duration 1,114 ms**.
- A separate agent reviewed timer ordering, synchronous finish, cancellation
  precedence and cleanup and reported no concrete blocker. That was source
  review, not an independent execution.
- No user native store or configuration was used. Runtime overrides were
  cleared, XDG directories were private, and live tests were disabled.
- Windows confirmation of this new fix is deferred to the parent-owned CI
  rerun; Linux proof is not claimed as Windows runtime proof.

## Primary sources

- Qt QNetworkReply error/abort contract:
  https://doc.qt.io/qt-6/qnetworkreply.html#NetworkError-enum
- Qt request timeout defaults and idle semantics:
  https://doc.qt.io/qt-6/qnetworkrequest.html#setTransferTimeout-1
- Qt 6.12 public abort and transfer-timeout implementation:
  https://github.com/qt/qtbase/blob/v6.12.0/src/network/access/qnetworkreplyhttpimpl.cpp
- Windows event dispatcher timer registration/delivery:
  https://github.com/qt/qtbase/blob/v6.12.0/src/corelib/kernel/qeventdispatcher_win.cpp
  (retrieved blob `c8842b97abe8874c7ae3054472aec202313d8044`).
- QDeadlineTimer comparison and steady-clock implementation:
  https://github.com/qt/qtbase/blob/v6.12.0/src/corelib/kernel/qdeadlinetimer.cpp
  (retrieved blob `8fc4883fe8db1ff729a7c1c0035d62f08880a3bb`).


## Subsequent combined local result

Both changes are integrated at 145a2d3e19ee4421c0dbd5615753f60d551417e6. The complete configured Release build passed in 21.37 seconds without compiler warning/error diagnostics. Full TestDownloads and TestPlaybackControls passed **2/2 CTest entries**, process exit 0, in 22.47 seconds under the same private native-QPA policy. This is Linux integration proof; the next hosted matrix must verify the corrected Windows rows.

The focused new downloader suite separately recorded 31 Qt passes, zero failures and one existing opt-in publisher skip. The original 80 ms trickle regression was retained. See [validation.md](validation.md) for earlier complete and affected runs, and the PR checks for the exact pushed hosted revision.
