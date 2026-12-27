# Design Decisions

This document records current directions and distinguishes them from unresolved questions.

## D-001 — One current server-side state

**Status:** Accepted direction

Maintain one latest JSON state as the server-side source of truth rather than storing a complete JSON snapshot for every version.

Version history describes changes. A snapshot remains available as a fallback when a client's version is outside the retained history.

## D-002 — Versioned incremental changes

**Status:** Accepted direction

Clients identify the version they currently hold and request changes after that version. Clients apply changes in order and advance their version after successful application.

The exact version grouping and operation grammar remain open.

## D-003 — Two initial implementation variants

**Status:** Accepted direction

Limit the initial scope to V1 and V2.

- V1: binary/bit-oriented internal storage with incremental changes serialized for text-friendly transmission.
- V2: UTF-8 text representation for stored and transmitted change records, avoiding Base64 conversion.

Both variants must preserve equivalent logical synchronization behavior.

## D-004 — Keep transport separate from the core

**Status:** Accepted direction

SSE is a planned transport integration, but the core synchronization engine should not depend on SSE-specific framing or connection behavior.

## D-005 — Client reconstructs state

**Status:** Accepted direction

The client applies incremental changes to its existing state. The server should make prepared changes available rather than reconstructing the full client state for every request.

## D-006 — Stable IDs for list-like data

**Status:** Proposed design direction

The design uses stable item IDs and a separate order representation to distinguish item identity from position. Exact operation semantics need formal specification.

## D-007 — Evaluate arena allocation rather than assume it

**Status:** Open evaluation

An existing arena/container allocator may be useful for selected engine allocations. Its suitability depends on object lifetimes, resizing, fragmentation, concurrency, and memory limits. It should be benchmarked and reviewed before becoming a core dependency.

## Open decisions

- Exact V1 binary layout.
- Exact V2 UTF-8 record grammar.
- Escaping and delimiter rules.
- `null` versus deletion semantics.
- Update atomicity and concurrency guarantees.
- History retention and snapshot policy.
- Persistence and recovery.
- Error taxonomy and public API shape.
