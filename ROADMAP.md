# Roadmap

This roadmap describes planned work. Items are not marked complete until implemented and tested.

## Phase 0 — Specification

- [ ] Define synchronization semantics shared by V1 and V2.
- [ ] Define version creation and grouping rules.
- [ ] Define update atomicity and failure behavior.
- [ ] Define path representation and escaping requirements.
- [ ] Define JSON value and deletion semantics.
- [ ] Define list identity and ordering behavior.
- [ ] Define snapshot fallback and history-retention behavior.
- [ ] Record unresolved decisions in design notes.

## Phase 1 — C foundation

- [ ] Establish repository layout and build system.
- [ ] Define error handling and result conventions.
- [ ] Define allocation and ownership rules.
- [ ] Evaluate the existing arena allocator against engine allocation patterns.
- [ ] Add unit-test infrastructure.
- [ ] Add sanitizers and compiler warnings where supported.

## Phase 2 — V1 baseline

- [ ] Implement JSON input parsing or integrate a suitable parser.
- [ ] Implement current-state representation and updates.
- [ ] Implement change detection.
- [ ] Implement version management.
- [ ] Implement binary/bit-oriented internal storage.
- [ ] Implement change retrieval by client version.
- [ ] Implement client-side application.
- [ ] Implement snapshot fallback.
- [ ] Add correctness and edge-case tests.

## Phase 3 — V1 benchmarks

- [ ] Create repeatable workload generators.
- [ ] Measure memory usage.
- [ ] Measure update CPU and latency.
- [ ] Measure query CPU and latency.
- [ ] Measure storage size.
- [ ] Measure transmitted payload size.
- [ ] Save benchmark environment and raw results.

## Phase 4 — V2 UTF-8 representation

- [ ] Specify the UTF-8 record grammar.
- [ ] Implement UTF-8 record storage.
- [ ] Implement UTF-8 record decoding.
- [ ] Ensure direct text transmission without Base64.
- [ ] Reuse V1 synchronization semantics and correctness tests.
- [ ] Add Unicode and malformed-input tests.

## Phase 5 — Comparative evaluation

- [ ] Run V1 and V2 on identical workloads.
- [ ] Compare memory, CPU, storage, latency, and network payload.
- [ ] Document trade-offs and results.
- [ ] Decide which variant is appropriate for each deployment scenario.

## Phase 6 — Transport integration

- [ ] Define a transport-neutral engine API.
- [ ] Add an SSE adapter.
- [ ] Define reconnect behavior using the client's last applied version.
- [ ] Test interrupted connections and catch-up.
- [ ] Verify snapshot fallback over the transport.

## Later work

Persistence, crash recovery, concurrency, compaction, and additional transports should be planned after the core model and first two variants are stable.
