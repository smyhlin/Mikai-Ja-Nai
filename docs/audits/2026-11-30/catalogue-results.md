# Catalogue, title page, history and playback-link audit

Baseline: `811f997b39642cc258a7d818a0c131c65d4fd023` (v0.2.4.2). Implementation commits on the catalogue branch: `3dfc37bf80ae4fa9bb7652b0ee9759126d3c67bd` `779558de0cbd407afedaff62ffe3f4580d93dfc6` and the sparse/ownership series `f7d4eb70db1f351b265b9dc0bc141017732307b2`; integration commits may have different hashes after cherry-picking.

## Outcome and verification boundary

The change fixes specific user-visible transitions: choosing the next unwatched episode, retaining the chosen dub/provider, applying an explicit shared timestamp, recovering a failed source or dictionary lookup, retaining team filters while sorting, and keeping search cancellation actionable. It also bounds two caches, retires empty card index buckets and restores the grid scroll position.

The catalogue agent completed source review and `git diff --check`, added deterministic unit/UI regressions, and handed the commits to the integrating agent for the combined Linux/Windows build and test run. **The presence of a test is not a claim that it passed.** Use the main audit validation report for the executed results. No issue was closed by this component solely from source inspection.

The second implementation series addresses **#317 sparse episode construction** and **#324 episode ownership retention** together. It uses logical numeric ranges and explicit shared lifetime handles, with retained-entry probes and a maximum-integer range fixture. Their implementation is complete for integrated review; executed cross-platform and sanitizer results must still come from the main validation report.

## Per-issue disposition

| Issue | Implementation and remaining proof |
|---|---|
| [#315](https://github.com/smyhlin/Mikai-Ja-Nai/issues/315) | Supplies one progress snapshot; forward search skips watched runs. No-current manual marks preserve original first-episode behavior; all-watched keeps the anchor. Unit and TitlePage integration tests added. |
| [#316](https://github.com/smyhlin/Mikai-Ja-Nai/issues/316) | Memory-only negative TTL 120000 ms, cap 240, success/explicit retry clears. Episode pills remain reachable. Clock/cap tests added; shared-cache two-TitlePage-lifetime integration remains to verify. |
| [#317](https://github.com/smyhlin/Mikai-Ja-Nai/issues/317) | Second series keeps only actual source records in a sparse indexed numeric range and materializes visible missing slots. Checked range arithmetic and INT_MAX fixtures replace the eager model allocation; integrated validation pending. |
| [#318](https://github.com/smyhlin/Mikai-Ja-Nai/issues/318) | Shared label-only episode identity and bounded printable episode links; invalid formatter targets return empty instead of silently becoming title-only. Unit tests cover spaces/reserved delimiters, explicit zero, controls and invalid targets. |
| [#320](https://github.com/smyhlin/Mikai-Ja-Nai/issues/320) | Browser/copy actions resolve missing canonical slug asynchronously through shared detail lookup. Empty/missing slug reports failure rather than dispatching a slugless 404. Targeted context-menu/clipboard runtime coverage remains. |
| [#321](https://github.com/smyhlin/Mikai-Ja-Nai/issues/321) | Pending lookups are distinct from a five-minute, 240-entry success cache. Completion clears in-flight state on success and failure; failed keys can retry. Dedup/eviction runtime fixture coverage remains. |
| [#323](https://github.com/smyhlin/Mikai-Ja-Nai/issues/323) | Result-card retirement uses find/remove/erase so empty ref/image buckets do not accumulate. Long-browse heap/index instrumentation remains. |
| [#324](https://github.com/smyhlin/Mikai-Ja-Nai/issues/324) | Second series gives shared handles to live tabs, player sessions, pending callbacks and deferred buttons. Weak widget refs and a weak-only translation/diagnostics registry avoid ownership cycles. Retained-entry plateau tests added; integrated validation pending. |
| [#325](https://github.com/smyhlin/Mikai-Ja-Nai/issues/325) | Successful variant changes commit a per-session release/provider playlist. Existing known episode gaps remain visibly unavailable and stop a transition nonfatally. Pure source/ordering/gap test added; multi-player and EOF runtime matrix remains. |
| [#328](https://github.com/smyhlin/Mikai-Ja-Nai/issues/328) | Each quality waiter has typed success/failure callbacks, including immediate no-source refusal; live-session sequence/embed guards route nonfatal failure with backend codes to the requesting player. Dedicated multi-session/EOF/empty-result tests remain. |
| [#330](https://github.com/smyhlin/Mikai-Ja-Nai/issues/330) | Explicit link time uses setEpisodeStartPoint, including zero, independently of saved-history resume choice. Requires companion PlayerController implementation and target-duration tests. |
| [#331](https://github.com/smyhlin/Mikai-Ja-Nai/issues/331) | Cancel invalidates ordinary/team request generations, restores prior results or a retryable state, and ignores late replies. Controlled delayed-response UI regression added. |
| [#332](https://github.com/smyhlin/Mikai-Ja-Nai/issues/332) | Sort/order retain team browsing and call the team-scoped request; format bar survives retranslation. Team search/sort/order network-contract UI regression added. |
| [#333](https://github.com/smyhlin/Mikai-Ja-Nai/issues/333) | License-holder selection sets licensed=true and license_holders, clears title text, and creates a removable active chip. Structured query/removal UI regression added. |
| [#334](https://github.com/smyhlin/Mikai-Ja-Nai/issues/334) | One item delegate owns row mouse toggles; Qt retains keyboard behavior. Indicator, row and Space test asserts exactly one change each. |
| [#335](https://github.com/smyhlin/Mikai-Ja-Nai/issues/335) | Grid return restores saved vertical scroll after layout with request/mode guards. Existing list behavior retained; large-grid navigation UI proof remains. |
| [#336](https://github.com/smyhlin/Mikai-Ja-Nai/issues/336) | Dictionary completion refreshes the open dialog in place, retaining canonical drafts/search/section/year values; failed retry becomes usable again. Failure-then-success UI regression added. |
| [#337](https://github.com/smyhlin/Mikai-Ja-Nai/issues/337) | Active genre/tag chips use the same language-aware dictionary labels as dialog controls; seasons use translated labels; language changes rebuild chips without requests. Dedicated language-switch filter-chip assertion remains. |
| [#338](https://github.com/smyhlin/Mikai-Ja-Nai/issues/338) | A real rewind below 30 seconds clears an old offset/duration. Companion player suppresses progress before pending resume decision. Unit durability test added; integrated resume/start-over UI proof required. |
| [#341](https://github.com/smyhlin/Mikai-Ja-Nai/issues/341) | Catalogue integration wires player playbackLinkRequested through TitlePage/MainWindow to strict opener using queued connections. The drag/drop classifier belongs to player implementation. |

## Decisions that affect behavior

### Watch target and timestamp

Initial selection consumes a single `WatchHistory::progress` snapshot. If the current episode is watched, the resolver searches forward for the first available unwatched episode. If every later episode is watched, it retains the current anchor. A manual watched mark without a recorded current playback still opens the original first episode, preserving the existing UI contract. An explicit shared target has priority over both choices.

All three consumers—selection, title-page episode identity and shared links—now use the episode number when supplied and fall back to the API label when the number is absent. Links can represent a bounded printable label containing spaces or reserved URL delimiters. Formatting refuses an invalid requested playback target rather than copying an apparently successful title-only link.

An explicit `t=0` is meaningful. `setEpisodeStartPoint` applies the exact requested time using the companion player implementation, while saved history continues through `setEpisodeResumePoint`. A real playback position below 30 seconds removes the previous resume offset; player-side suppression before a resume decision prevents initial loading ticks from accidentally clearing it.

### Source choice and failures

On a successful variant switch, the host resolves the selected embed to its release/provider and commits a new playlist to that player session and controller. Existing known episode identities missing from the new source stay visible as unavailable choices. Next/previous/drawer/EOF use the session's selected source; a missing episode produces a nonfatal failure and leaves the old episode in place. It neither falls back to an old dub nor silently skips the missing story episode.

Quality extraction remains single-flight per embed. Each registered waiter has success and typed failure callbacks. Failures retain backend codes and only reach a still-live matching session after source sequence and current-embed checks. Reporting through `reportActionFailure` avoids starting recovery against an otherwise working stream. Fullscreen, EOF, concurrent-player and superseded-request scenarios still need the acceptance matrix recorded in #328; the static implementation does not substitute for those runtime checks.

### Bounded lookup recovery

Positive quality URLs retain the existing 30-minute TTL. `no_source` marks are separate memory-only entries with a 2-minute TTL and a 240-entry cap. Success and explicit retry remove a stale negative mark. A marked episode pill remains reachable so a viewer can retry without restarting the program, and the existing fetch waiter map prevents duplicate concurrent extraction.

Card metadata has a separate in-flight set, a 5-minute successful-result TTL and a 240-entry cap. Success and failure both clear the in-flight marker. A canonical browser/copy action joins any existing request and uses a fresh detail slug; a failed or slugless lookup produces the existing action failure instead of dispatching a known-bad slugless URL. No automatic retry loop was introduced.

### Catalogue state

Cancellation invalidates the relevant request generations and restores prior rows or a state with Retry/Back to Home. Late replies cannot replace that state. Team sorting retains the team identity and inline search text. Selecting a license holder sends `licensed=true` plus `licenseHolders`, and the removable active chip clears those criteria deliberately.

Filter mouse activation now has one check-state owner, so clicking an indicator cannot toggle twice. Space remains delegated to Qt. Dictionary retry updates the same open dialog: current canonical choices, draft year values, section selection and search strings survive both a failed retry and a successful reload. Active filter chips use the same localized dictionary names as the dialog, while request values remain canonical.

## Tests added or corrected

- `TestPlaybackSelection`: watched runs, all-watched anchor, in-progress priority, label-only shared target, selected release/provider ordering and unavailable episode gaps.
- `TestPlaybackLink`: labels with spaces/reserved delimiters, explicit zero, invalid controls, invalid/missing target and negative time refusal.
- `TestQualityCache`: deterministic negative TTL boundary, clock rollback, successful extraction clearing a negative mark and bounded negative entries.
- `TestWatchHistory`: rewind clears prior offset and duration while preserving another episode and current identity; durable reload.
- `TestFeedRender`: a real TitlePage opens the first unwatched episode after a seeded watched run; maximum sparse range stays within visible-slot allocation bounds;48 release switches and delayed/player transitions retain only live records.
- `TestPagers`: the final range label at `INT_MAX` is correct without overflow or a growing chip window.
- `TestPublicApiUi`: checkbox indicator/row/Space each toggle once; dictionary failure/retry/success preserves draft; team sort/order stay scoped; license holder uses structured filters and is removable; cancel ignores a deliberately held late response and can retry.
- Existing failing `TestPublicApiUi::titleMetadataPreservesUnknownCountsBadgesAndFutureAiring`: the test assumed the first context-menu action browsed a team. A favourite-team action now precedes it. The test selects the stable browse action identity and still checks the team name, localized caption and emitted exact team reference.

## Sparse ranges and explicit episode lifetimes

### #317: sparse numbered releases

The baseline expanded a declared total into one heap object for every missing integer episode per provider. The second series separates actual sources from the logical numbered range. An indexed map holds actual numbered rows; the declared total is one integer. Missing entries are created only for the displayed subpage (at most52) or the existing “Show entire range” page size (140). Returning to another range releases those placeholders. The pager uses positional labels directly and never constructs a string list of the declared range.

Page counts avoid overflowing addition, range endpoints are bounded by subtraction, and RangePager products widen to64-bit arithmetic. The new fixture supplies only two actual sources and declares `INT_MAX` episodes, jumps repeatedly near the final range, and checks the retained live-record count stays at most54. A jump outside the supported integer range is refused without changing page. The pager's final-page label gets a separate boundary test.

Bulk history marking enumerates actual source episodes in the selected provider, excluding synthetic unavailable metadata slots. This makes opening the history menu and applying its choice proportional to real source rows; it cannot allocate billions of history strings because a server declared a large missing range. Existing contiguous and special-identifier ordering tests remain applicable. This is an intentional clarification of the old implicit-placeholder behavior.

### #324: episode entry lifetimes

The baseline `ownedEntries_` collection retained every episode record until page shutdown. The second series removes it entirely. Tab source/display lists, live player sessions, quality/track waiters, completion-map keys and deferred button callbacks each retain shared handles only for records they can still use. The record points back to widgets through `QPointer`, so widget destruction is safe and there is no strong ownership cycle. Callbacks retain their previous-source record while sequence checks decide whether a reply is stale; release replacement cannot turn that check into a dangling-address comparison.

A weak-only registry supports language updates and a `liveEpisodeEntryCount` diagnostic. Amortized pruning bounds expired weak control blocks without retaining any record. The tests measure retained live objects, not process RSS or cumulative allocation calls. They cover48 release switches,12 sparse range jumps, a delayed extraction crossing release replacement and24 successful previous/next transitions on the surviving player. Existing playlist, watched-state and special-identifier regressions remain in the suite. Multi-player teardown and sanitizer execution still need explicit results in the validation report.

## Historical scope reconciliation

The complete intake is in [github-inventory.md](github-inventory.md) and its [per-record JSON matrix](github-issue-matrix.json). All 328 issues and 24 PRs were fetched with all 96 discussions. This does not turn 290 closed historical issues into current-head runtime proofs. Preserve the documented false-positive closures (#157/#172/#174/#179/#180), reconcile stale status prose (#15/#16), and explicitly track the still-deferred account/device-auth scope from #37 and the first-class Teams navigation contract from #134. Open regressions already have precise issue links; creating duplicates would weaken traceability.
