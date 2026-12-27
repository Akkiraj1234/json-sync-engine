# Development Guide

## Status

The project is at an early stage. This guide records development expectations and the intended workflow; exact build commands will be added once the build system is selected.

## Prerequisites

The engine is planned in C. The compiler version, build system, JSON parser choice, and supported platforms have not yet been finalized.

## Development principles

- Keep the core synchronization model independent of transport.
- Make ownership and allocation lifetimes explicit.
- Prefer correctness tests before performance optimization.
- Keep V1 and V2 behaviorally equivalent.
- Avoid marking planned functionality as implemented.
- Record important design changes in `design-decisions.md`.

## Suggested source layout

The following is a proposed organization, not a required final layout:

```text
include/
    json_sync/
src/
    json/
    state/
    diff/
    version/
    storage/
    snapshot/
    client/
tests/
benchmarks/
docs/
```

Adjust the layout as the actual module boundaries become clear.

## Testing expectations

Tests should cover:

- Primitive values and nested JSON objects.
- Repeated updates to the same path.
- Multiple changes within one version.
- Deletion and JSON `null` behavior.
- List item identity and order changes.
- Unicode strings and escaped characters.
- Invalid paths and malformed records.
- Version ordering and missing history.
- Snapshot fallback.
- Failed updates and atomicity.
- V1/V2 logical equivalence.

## Memory and safety

- Document which component owns each allocation.
- Define when objects and buffers may be released.
- Check allocation failures.
- Avoid returning pointers whose backing storage may be invalidated.
- Use sanitizers and leak checks where available.
- Evaluate arena allocation against actual lifetimes rather than using it indiscriminately.

## Benchmarks

Benchmarks must use equivalent data and operations for V1 and V2. Record compiler, build flags, machine details, workload size, update distribution, client lag distribution, and raw results.

Measure memory, CPU, storage, payload size, throughput, and latency separately.

## Contribution workflow

1. Read the architecture and relevant design decisions.
2. Keep changes focused.
3. Add or update tests with implementation changes.
4. Run the available test suite and safety checks.
5. Update documentation when behavior or decisions change.
6. Include benchmark evidence for performance claims.
