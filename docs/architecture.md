# Architecture

## 1. Purpose

JSON Sync Engine is intended to maintain a current JSON document and synchronize clients using versioned incremental changes instead of repeatedly sending full documents.

The architecture prioritizes:

- A single current server-side state.
- Incremental change history.
- Low-cost reads for clients that are close to the current version.
- Bounded history with snapshot fallback.
- A transport-independent core.
- Comparable V1 and V2 implementations.

This document describes the intended architecture, not an assertion that these components are already implemented.

## 2. High-level model

The logical system contains three primary data concepts.

### Current state

The latest JSON document. It is the server-side source of truth.

### Versioned changes

Each accepted update produces a new version and records the changes associated with that version. Versions describe changes rather than storing a complete copy of the document.

### Change history

A retained sequence or index of versioned changes that can be queried by client version. The exact physical layout is an implementation decision still to be finalized.

Conceptually:

```text
                 Incoming JSON update
                         |
                         v
                 Parse / validate
                         |
                         v
                 Identify changes
                         |
                         v
                 Assign new version
                         |
              +----------+----------+
              |                     |
              v                     v
        Update current state   Store change records
                                    |
                                    v
                              Version history


Client version --------------------+
                                   |
                                   v
                           Query change history
                                   |
                                   v
                         Return changes after version
```

## 3. Update path

The intended update flow is:

1. Accept an input update.
2. Parse and validate the input.
3. Determine which JSON paths changed.
4. Prepare the change records.
5. Assign a new version according to the versioning rules.
6. Update the current state and retained history consistently.

The order and atomicity guarantees need to be specified before implementation. A failed update must not leave the current state and version history inconsistent.

The original design describes identifying changed fields and moving their latest values into a new version bucket. The precise handling of repeated changes to the same path across versions must be defined in the protocol and storage design.

## 4. Read and synchronization path

A client supplies the version it currently holds. The engine returns the retained changes after that version, in the order required for reconstruction.

The intended read path should avoid parsing the full JSON document, recomputing diffs, reconstructing a snapshot, or re-encoding stored records for every request. Change records should be prepared during update processing and be available for efficient retrieval.

If the requested history is no longer retained, the client must receive a snapshot fallback rather than an incomplete change sequence.

## 5. Client responsibilities

The client:

- Stores its current JSON state.
- Tracks the version represented by that state.
- Applies received changes in order.
- Advances its version only after successfully applying the corresponding changes.
- Reconnects or requests again from its last successfully applied version.
- Replaces its local state when instructed to use a snapshot.

Client-side application and version advancement should be treated as one logical operation to avoid recording a version that was not fully applied.

## 6. Lists and identity

The design proposes stable IDs for list-like data instead of relying only on numeric positions. Item identity and presentation order are represented separately.

Conceptual example:

```json
{
  "hobbies": {
    "items": {
      "h1": "art",
      "h2": "sketch"
    },
    "order": ["h1", "h2"]
  }
}
```

An item update can address `hobbies.items.h2`, while ordering changes can update `hobbies.order`.

The exact rules for adding, deleting, moving, and replacing list items remain to be formalized.

## 7. Snapshot fallback and retention

Incremental reconstruction is possible only while the server retains a complete chain of changes from the client's version.

If the client version is older than the minimum supported history, the server must return a current snapshot with its corresponding version. The client replaces its local state and resumes incremental synchronization from that version.

History retention policy, snapshot frequency, and storage reclamation are open design decisions.

## 8. Transport boundary

The core engine should not depend on SSE. It should expose operations that allow a transport adapter to:

- Submit or apply state updates.
- Query changes after a version.
- Obtain a snapshot when required.

An SSE adapter can later frame prepared records as events. The core should not contain SSE-specific framing logic.

## 9. Proposed C module boundaries

These are proposed responsibilities, not finalized filenames or public APIs.

| Component | Responsibility |
|---|---|
| JSON parser/representation | Parse input and represent JSON values and paths |
| State manager | Own and update the current JSON state |
| Diff/change detector | Identify changed paths and values |
| Version manager | Assign and validate versions |
| Change store | Store and retrieve prepared versioned records |
| Snapshot manager | Produce and manage snapshot fallback |
| Client/applier library | Decode and apply records to client state |
| Transport adapter | Expose engine operations over a transport such as SSE |

Keep ownership and lifetime rules explicit across module boundaries. The arena allocator may be evaluated for suitable allocations, but should not be assumed to fit every object lifetime.

## 10. Correctness invariants to establish

Before optimizing, tests should establish at least these invariants:

1. Applying a complete retained change sequence to a matching client state yields the same logical state as the server's current state.
2. Changes are applied in the required order.
3. A client never advances its version after a partial or failed application.
4. The current state and version history cannot diverge after a failed update.
5. A request outside retained history triggers snapshot fallback.
6. V1 and V2 produce equivalent logical results for the same update sequence.

## 11. Open design questions

The following are not settled by the current design notes:

- Exact record grammar and escaping rules.
- Whether a version contains one operation or multiple operations.
- Explicit distinction between a JSON `null` value and deletion.
- Semantics for replacing objects and arrays.
- Atomicity and concurrency model for updates and reads.
- Version overflow and persistence behavior.
- Retention limits and snapshot policy.
- Exact binary layout for V1 and UTF-8 record layout for V2.
