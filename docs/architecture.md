# Client architecture and persistence

The client is a Qt/C++ controller with a QML interface. A single `Lem` instance is exposed as the
`lem` context property. QML reads projections and invokes controller actions; mutating a JavaScript
copy is not a durable edit.

## Source map

| Source | Responsibility |
| --- | --- |
| [main.cpp](../app/src/main.cpp) | Application identity, storage setup, QML engine and isolated smoke-test entry point |
| [Lem.h](../app/src/Lem.h) | Public properties/actions, notifications and operation guards |
| [Lem.cpp](../app/src/Lem.cpp) | Catalogue/report navigation, answer editing, media admission, persistence and closure |
| [LemOffline.cpp](../app/src/LemOffline.cpp) | Journals, synchronization, acknowledgements, conflicts and independent copies |
| [LemInterventions.cpp](../app/src/LemInterventions.cpp) | Corrective contracts and station jobs, direct assignments and offline access to the report for a particular visit |
| [LemReportGroups.cpp](../app/src/LemReportGroups.cpp) | Scoped QVE/measurement copying, signature drawing/photo import and multi-file evidence |
| [Main.qml](../app/qml/Main.qml) | Role-aware destinations, account sections, management areas, report actions and return paths |
| [TaskRow.qml](../app/qml/TaskRow.qml) and [TaskButton.qml](../app/qml/TaskButton.qml) | Whole-row navigation, expandable settings and wrapping action labels |
| [WorkOrders.qml](../app/qml/WorkOrders.qml) and [Interventions.qml](../app/qml/Interventions.qml) | Order filtering and planning, station selection and request details. Opening an order from a request preserves the return destination. |
| [ReportPdf.cpp](../app/src/ReportPdf.cpp) | Native Qt painting bridge for the common PDF layout and local evidence |
| [Checklist.h](../app/src/Checklist.h), [Measurements.h](../app/src/Measurements.h) | Connector questions, editable-v6 corrections, measurement formatting and validation |
| [AppStorage.h](../app/src/AppStorage.h), [SafeStorage.h](../app/src/SafeStorage.h) | Storage migration, scoped paths and private-file safeguards |
| [NetworkSecurity.h](../app/src/NetworkSecurity.h), [EvidenceMedia.h](../app/src/EvidenceMedia.h) | Reply limits/redirects and bounded native evidence handling |
| [ServerSettings.h](../app/src/ServerSettings.h), [Theme.h](../app/src/Theme.h) | Server preference migration and appearance defaults |

The Entra build opens the system browser and exchanges a one-use code using PKCE. Android requests a native return. On a supporting server, the user taps **Regressar à LEM** in the browser to reopen the app. The app checks the returned state against its pending sign-in before exchanging the code. Desktop clients and Android clients using an earlier server receive the code through a temporary loopback endpoint. Server selection and account UUID scope offline state. The legacy build submits credentials through its existing password flow.

On shared devices, **Entrar com outra conta** sends the selected email to the server and starts native sign-in with a one-use selection reference. The server requests fresh Microsoft authentication and checks that the authenticated LEM account matches the selection. **Entrar com Microsoft** continues to use the browser's existing Microsoft session.

## State and notifications

`m_reports` holds reports by UUID; `m_current` is the selected report mirrored back into that
collection after edits. `m_template` supplies the selected checklist. `m_catalogues` caches contract
catalogue summaries, while `m_user` and `m_token` describe the local account/session.

Opening an uncached report clears the previous editing target. The catalogue or PCVE sheet
stays visible until the requested report UUID is available. If the report has since been
removed, the sheet refreshes its history. Offline history uses the physical station UUID,
then the cached membership link. A historical report with neither link can still be matched
by the station's immutable spreadsheet ID within the user's accessible contracts.

The PCVE sheet is sized and centred within the application window’s content item.
On Android the popup overlay can retain its old dimensions after a live density change.
Only the details and report history scroll, keeping the Close action within reach.

| Signal/state | Contract |
| --- | --- |
| `currentChanged`, `photosChanged` | Report and photo projections; answer edits must not recreate unchanged thumbnail delegates |
| `sectionsChanged`, `contractsChanged`, `chargersChanged` | Model-specific changes; catalogue progress alone should not refilter/rebuild the UI |
| `localSaveStateChanged` | Journal backlog/error state |
| `operationChanged` | Coalesced transfer/progress presentation |
| `changed` | General state reconciliation; avoid using it for every transfer byte |
| `saving`, `busy`, `syncing`, `refreshing` | Different operations with different edit/navigation guards |

`online()` checks for an active session token. Requests can still fail after a successful login
or restoration. Background synchronization can
coexist with typing. Identity changes, cleanup, closure and group-copy operations have stricter
guards.

## Durable local state

`AppStorage::prepare()` selects the application data root. `last-user.json` stores the server,
local identity and a digest that matches the credential saved by `SessionStore`. The token is
protected by Android Keystore, Windows DPAPI, Apple Keychain or Linux Secret Service. The server
preference is stored in QSettings. The account cache is scoped by a server-URL hash and user UUID.

On startup the cache opens immediately. A saved token for that server and account becomes active
after a successful authenticated catalogue request, then the client checks for version notices
and resumes pending synchronization. A failed connection leaves the token pending for retry.
HTTP 401 or 426, explicit logout and switching servers clear the saved credential while preserving
report files. Session validity and expiration are enforced by the server.
If another request ends the session while a report response is in flight, the queue keeps
acknowledged progress and pauses before the next request. After a temporary network failure,
the next batch in the same session starts with the eligible report after the interrupted one
and wraps around. Other reports can still sync when one attachment keeps timing out.

On Android, a transfer started while the app is visible requests a foreground service.
When the user taps Sync during a catalogue refresh, the service stays active across
the delay before the queued upload. When Lem reopens with an interrupted upload,
protection starts during saved-session validation. A held draft alone waits for
the technician to tap Sync or leave the report. Uploads and scheduled jobs require
successful authentication. Automatic retry timers alone leave the service idle.
If Android refuses the start or times out the service, returning to Lem requests it again
while the queue is active. Only one start can be pending. Battery restrictions can also
remove foreground status without destroying the service. When the user returns with
work still pending, Lem checks the service type and requests foreground status again
if needed. Returning can also reacquire an expired 30-minute CPU wake lock. An active
lock keeps its original deadline. If Android refuses the lock, the transfer can still
run while the CPU is awake.
Android's persistent work-order job checks the inbox. A stopped poll or one from a
signed-out session discards a pending notification before posting and acknowledging it.
Report uploads need the Qt controller to be running.

| File | Purpose |
| --- | --- |
| `cache.json` | Full metadata checkpoint, reports, catalogues, selected contract and local tombstones |
| `edits/<report-id hash>.json` | Newer per-report journal snapshot |
| `photos/<evidence UUID>.<extension>` | Private image/video files; paths and acknowledgement metadata are kept in JSON |

`queueEdits()` coalesces input for 20 ms and writes an immutable snapshot through `QSaveFile`. A
completed write clears a pending entry only if it still matches the snapshot written. Newer typing
stays queued. `flushEdits()` is a blocking durability boundary; `persist()` checkpoints before
removing old journals. Startup replays newer eligible journals, excluding tombstones and mismatched
owners.

Starting a new intervention and saving correction dates use `checkpointReport()`.
It flushes ordinary journaled edits before atomically writing a cache with the proposed
report. The editor and sync queue see the proposed draft or dates only after commit.
On failure, the previous report state and its journals stay recoverable. The catalogue
offers another attempt at **Nova intervenção**, and the date dialog keeps the entered
values for retry. The ordinary `persist()` contract remains a success flag for callers
checkpointing their current state.

Cache and journal reads validate JSON and the essential report structure. An unreadable or incomplete
local store is a recovery condition: the client reports a local-save error and suspends report metadata writes,
synchronization and evidence cleanup. It preserves the original files rather than replacing them
with an empty account. It does not repair corrupt bytes automatically; restore/recover the affected
files and restart/reload before resuming work.

A successful UI edit is not the same as a completed disk write or server acknowledgement. Surface
`saving` and `localSaveError`; do not remove evidence after a failed save.

## Synchronization and acknowledgement merging

```mermaid
flowchart LR
    Edit[Edit report] --> Journal[Write local journal]
    Journal --> Draft[Send draft answers]
    Draft --> Media[Delete and upload evidence]
    Media --> Close[Send closure if locally closed]
    Close --> Merge[Merge acknowledgements into latest local state]
```

The queue is derived from report state, not a separate queue database. Important fields are `dirty`
, `revision`, `_edit_seq`, `_defer_photo_sync`, `deleted_photos`, `_inflight_payload`,
`_inflight_revision` and `_conflict`.

- `revision` is the last known server revision. `_edit_seq` tracks local mutation order; they are
  not interchangeable.
- Creation queues immediate synchronization. The local journal persists `_defer_photo_sync` for
  subsequent report edits, including answers, copies, correction times and attachments. Pauses
  and section changes leave the hold in place. Leaving the report, including switching intervention
  or contract, releases pending work. Manual synchronization can send held work. Closure clears
  the hold and preserves the evidence-first completion sequence.
- A manual request queued during saved-session validation, a catalogue refresh or another
  operation records the owned, held report IDs and edit sequences in memory. When the
  queue runs, it releases only unchanged holds. A manual request bypasses any earlier
  automatic retry delay.
  Signing out, invalidating the session or loading another user discards that request.
- If the protected session record is unavailable at startup, foreground entry and
  manual synchronization retry the read. The account, server, authentication mode
  and token digest must match. Server validation still precedes report transfers.
- When leaving an eligible edited report, Android requests transfer protection
  during the short delay before upload. A queued manual request also signals the
  service during a local import and keeps it through the receive pass. A long
  automatic retry delay alone does not keep the CPU awake.
- A network change can arrive before the previous socket reports failure. The
  client remembers that change for the current request and schedules a short
  retry after a transport failure. A new route can also shorten a pending
  transport retry. HTTP errors keep their automatic retry deadline.
- Before cropping or rotating a cached photo, the editor checks completeness and any
  recorded size and SHA-256 digest. It decodes the verified bytes with EXIF orientation.
  An incomplete source leaves the original attachment and deletion queue intact.
- For a new attachment, the client counts and hashes bytes as the multipart request
  reads them, restarting the calculation on rewind. It checks the ID, byte count and
  SHA-256 receipt before marking the attachment uploaded. A mismatch keeps it pending.
- Android camera results wait for the owner of the cached draft. The attachment ID uses the
  report UUID, unique temporary capture name and content hash. After a restart, a repeated
  result can reuse a matching verified local file or server receipt. An intact replay
  can restore a missing private copy or an exact prefix before upload. A different file
  is left untouched. A separate capture of the same bytes has its own identity.
  The system picker stages the selected image or video in a temporary file before
  replacing the capture file. An interrupted copy cannot override a new selection.
- Projection and copying use permanent question keys. Read-only ANT rows retain historical media
  but never affect active validation. Desktop comparison results stay in memory. Restore requires
  a fresh server revision and refreshes the current record after acceptance.
- Transient failure backs off from 30 seconds up to 600 seconds. A cached catalogue normally
  refreshes after 15 minutes.
- A locally closed report is uploaded as a draft until its evidence is reconciled; closure is sent
  last.
- Upload selection includes only reports owned by the logged-in user. Read-only copies are never
  uploaded. The server independently checks the current owner for answers, closure and evidence.
- Manual synchronization also refreshes the selected catalogue and the open report when it has no
  local edits. Catalogue summaries carry server revisions; a stale clean copy cannot mask a newer
  server status/owner. Opening another owner's clean cached report checks the server again.
- Dirty reports are retained for conflict handling rather than replaced by a background download.
- Before a PUT, a durable in-flight fingerprint allows recognition of an accepted request whose
  acknowledgement was lost. Keep up to eight earlier payload digests for the same expected
  revision. A delayed PUT can commit between a restart GET and the next PUT. On a matching
  revision rejection, read once more and verify the accepted payload before sending newer edits.
  An incomplete response leaves the journal pending. Clear earlier digests on revision change
  or completion.
- Check the stored length of a queued attachment, when available, before streaming it. Validate
  the PNG end checksum on import while keeping older accepted images readable.
- `mergeSync()` reads the latest local report and merges acknowledgement facts. An older response
  must not overwrite newer typing or clear a newer edit sequence.
- Queue evidence deletion even after a lost upload response. The server may already have the bytes.
  Before sending DELETE, save whether the server listed the photo in `_inflight_delete_present`.
  A photo already absent cannot explain a revision increase. Older journals lack this marker.
- A replacement can also remove the original UUID. Check `last_revision_replaced_photo` when
  recovering a one-step revision advance. If an older server omits the flag, an unfamiliar
  attachment UUID requires review. Preserve the queued deletion and newer edits on conflict.
  A false flag rules out a pending replacement even if both photo IDs and the digest match.
- Retry opening a correction with the saved request ID. After a conflict, check that ID on the
  server. Only a confirmed HTTP 410 retires it. The next explicit attempt can then use a new ID.

Capture report/evidence IDs before asynchronous work, then re-read the latest state when applying
results. Do not assume the page, account, selected report or answer value is unchanged.

## Conflicts, deletion and cache policy

401 clears the token while retaining local work. Permission/revision conflicts preserve protected
work for comparison or an independent copy. After HTTP 413 or 422, automatic sync skips the
rejected edit until the draft has a newer edit sequence. The comparison uses the sequence sent
with the request so an edit made while waiting for the reply can also be retried. Saving only the
dates of an administrator correction schedules a sync of the private draft. Replacing the closed
original still requires explicit confirmation and server acceptance.

A confirmed **410** tombstones the original report UUID. If the signed-in owner has pending edits, the
same atomic checkpoint creates a separate read-only recovery copy and retains its private evidence.
The recovery copy stays out of the upload queue. Clean deleted copies relinquish their private files
only after the checkpoint succeeds. A draft deletion also sends a digest of the acknowledged evidence
list, so a new upload can invalidate a delete even when the answers revision is unchanged.

Explicit refresh refuses to overwrite dirty local work. Opening cached metadata does not download
every original. Offline download pins a report and fetches missing files with four concurrent requests.
`requestPhoto()` streams to a private `QSaveFile`, retries transient failures at most three times,
and resumes evidence using `Range`/`If-Range` with its SHA-256 digest. A full 200 response safely
restarts the file for compatibility with older servers. Only validated, complete files are published.
Batch metadata is checkpointed every eight successes and at completion; startup reconciles atomic
files committed between checkpoints. Authentication/access failures stop the batch; other failed
items preserve the rest of the queue. Local evidence cleanup retains report metadata and only removes eligible synchronized
private files. Unsaved, unacknowledged, dirty or conflicted work remains protected. Automatic eviction also
requires a confirmed server revision and no pending evidence deletions.

`currentReportDownloadingPhotos` includes the selected report's bulk and individual evidence
requests. Report actions use this scope, while session changes and global cleanup retain the global
transfer guard. Download callbacks always retain their original report ID, so deleting a different
draft cannot redirect bytes or restore that draft. The QML menu and confirmation use the same scope.

HTTP 423 during sync marks all locally known reports in that contract with private
`_contract_unavailable` metadata. It does not clear dirty state, advance revisions or create an
ownership conflict. Checkpoints preserve the suspension across restart; the sync queue skips it
and processes other contracts. Only a successful active-contract refresh clears this marker after
restoration. The API independently enforces retention for reads, new/existing reports and evidence.
Manual synchronization requested during an active operation retains its receive/refresh intent
until the scheduler can run it; it must not degrade into an upload-only automatic attempt.
Report-specific rejections leave the remaining reports in the current batch, so an unavailable
contract cannot cancel an explicit correction retry for a different contract. If a manual
refresh confirms that a contract is active again, its pending identity corrections each get
one recheck. The normal handling for ownership and revision conflicts still applies.

## Copying and signatures

An independent report backup remaps signature references to its new evidence IDs, preserving the
signer, timestamp and image bytes. An invalid or missing source signature reference blocks the copy.
When creating the copy and again before opening the server version, a worker checks file sizes
and recorded digests where available. It compares all original and copied SHA-256 values,
including duplicate counts, because the new IDs and server ordering can differ.
This includes `legacy_signatures`: their old question keys can point to evidence migrated into
ANT, so validate the referenced PNG rather than requiring a current-question checkpoint match.
Independent copies remove the source UUID's `frozen_upload` transfer marker before migration.
Rejected historical closures also remove this marker when reopening locally; otherwise the guard
would leave the recovered draft permanently uneditable. The current-draft PUT migrates it atomically.
Sync skips an unchanged payload PUT only if the form version and historical-upload marker also
match. Identical answers must not leave a recovered draft stranded in the old server form.

A group copy stages fresh evidence IDs/files, verifies source metadata/digests and commits only
after all files are durable. Unrelated fields remain editable and are read from the latest target at
commit. One copy can wait behind the other group; that pending request is in memory and is not
recovered after closing the application.

Desktop `importSignature()` reads a local JPG/PNG, bounds input, prepares an image no larger than
700 × 700 and passes normalized PNG data to `saveSignature()`. The signature reference records the
signer and timestamp. Replacing it creates a fresh evidence ID; changing the signer invalidates the
old reference. Android uses drawn signatures in the current UI.

See the [shared report contract](../../Common/docs/report-contract.md) for exact field rules and
[Field workflow](field-workflow.md) for user actions.

## Shared PDF presentation

`ReportPdf.cpp` runs `shared/report/layout.js` through QJSEngine and supplies Qt drawing
primitives. The server's `pdf_worker.py` uses the same model, bundled fonts and artwork.
New Qt or font versions must pass the cross-renderer checks in the test guide.
`withContractPresentation()` overlays only live contract presentation on cached report
metadata. Refresh/load reconciles that field independently of dirty flags, edit sequence,
owner, answers and report revision. Export applies the newest received presentation;
old snapshots still default to Lem when no presentation is available.

`ReportBundle.h` streams a standard stored ZIP with CRC32, UTF-8 names and data descriptors.
Current exports apply `export_identity` to a temporary copy. Online reads obtain it with
`include_identity=true`. The batch exporter matches catalogue entries by membership ID
and refreshes the destination name. Pending local closures can use the contract presentation
endpoint with their charger ID. Explicit revision requests keep historical data.

Closed reports with all originals use local PDF/ZIP generation on the worker pool, including offline
pending work. The ZIP includes sanitized public JSON and hashes originals while writing; it excludes
local paths and synchronization internals. Desktop output is atomic. Android stages the archive
before copying to the selected content URI. Missing local evidence selects the existing server
fallback for synchronized reports. Network PDF/ZIP output is staged on disk and copied in bounded
blocks. Regenerated archives restart on retry. Only a requested range with a saved digest
can resume a transfer. A partial response to a full GET never replaces the destination.

Administrator correction starts with a server-cloned draft and preserves the source until the
commit acknowledgement. `correction` records source/editor/state; ordinary edit controls apply
only to the editor on compiled Windows/Linux desktop targets. Final sync uses the replacement
endpoint, then restores the original technician owner. Lost acknowledgements are recovered before
ordinary owner mismatch handling. Replacement tombstones preserve dirty local copies as conflicts;
independent draft copies strip correction metadata. A failed local checkpoint keeps the editor
eligible to retry, rather than stranding a dirty report under another owner. Local copies of cloned
evidence use independent files; deleting the source cannot invalidate replacement paths.

Manual Sync revalidates a pending correction blocked by a station identity conflict, including
conflicts cached from earlier servers. The client clears the conflict when the server confirms the
replacement and the new report is checkpointed. Ownership and revision conflicts use their usual
recovery flow.

## Work orders

The planner can combine preventive memberships, corrective interventions and commissioning
interventions, including separate visits at the same PCVE. References identify individual
interventions in the picker and the saved order. A commissioning row has no commercial contract.

The WorkOrders screen uses LemWorkOrders.cpp for scoped planning, revisioned edits and report navigation. The account-scoped cache preserves the last accepted list. Existing report synchronization uploads a technician's draft. The server resolves the corresponding membership on acceptance. The server publishes membership IDs for limited contracts so refreshing one contract preserves all other authorised offline rows. Offline edits carry their work item ID for recovery after a colleague finishes. Desktop compares both revision and attachment count for followed drafts and fetches missing originals into the private evidence cache. WorkOrderJob polls the authenticated inbox independently of the Android activity using the existing encrypted session, system notification permission and a per-installation receipt identifier.

### Durable field handoffs

The temporary `work_order_not_started` reply defers only its report. The cache stores the retry time alongside the UUID, answers and evidence. Manual Sync can recheck immediately. Automatic Sync rechecks after a short interval even when the intervention's future order belongs to a different crew. On load, an older checkpoint with the specific planning refusal is eligible again. Revision and ownership failures keep their normal conflict handling.

Intervention catalogues select the current report and identify read-only recovery drafts. The individual handoff uses the selected technician plus the report ID and revision from the catalogue. A server acknowledgement refreshes the intervention.

A cancelled order leaves the account cache 24 elapsed hours after its recorded cancellation. A local timer updates an open list or detail view, including offline. Loading a profile, resuming the app and receiving a fresh list also enforce the cutoff. Reports and evidence have their own retention lifecycle.

Existing drafts remain reachable from a detached visit. Resolved visits open their advertised reports
even after the pending-work contract disappears from the technician catalogue. The work-order list
offers owner-scoped local recovery when a grant or visit disappears or sync protects a conflict.
Recovery exports contain the saved report data and local evidence in a ZIP.

Desktop locks the profile before migration or journal replay. The lock lives beside the profile so copying legacy files preserves the active lock. A second process can write after the first exits.

Scoped offline reports retain their original item UUID. A changed order grant triggers permission, owner and revision checks before edits resume. When two crews claim the same item, the order opens the acknowledged report by default and exposes the other local UUID separately. Recovery export includes the local answers, original files, pending removals and identifiers of server-only files.

The client verifies a report response's identity and shape before replacing cached state. Synchronization merges the server's attachment list with pending local additions and removals. An online export checks a known report UUID before writing the selected file. Contract exports can include legacy detached memberships. The server omits IDs held for 14-day recovery and returns their reports again after restoration.
