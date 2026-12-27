# JSON Sync Engine

A memory-conscious C engine for maintaining JSON state and synchronizing clients through
versioned incremental changes.

The central design goal is to avoid repeatedly storing and transmitting complete JSON
documents when only a small part of the state has changed.

## Project status

This repository is in its early design and build-infrastructure stage. The C library and
Python extension currently contain smoke-test placeholders only. Synchronization behavior,
wire-format details, and the public API are not implemented yet.

## Design overview

The system is intended to maintain:

- One current JSON state as the server-side source of truth.
- Versioned records describing changes to that state.
- A way for a client to request changes after the version it already has.
- Snapshot fallback when the required change history is no longer available.
- Client-side application of changes to reconstruct the latest state.

The conceptual change representation in the design notes is:

```text
version|path|value
```

This is a conceptual example, not a finalized wire-protocol grammar.

## Planned implementation variants

The initial scope is limited to two variants:

- **V1 — baseline:** conventional implementation with bit-oriented/binary internal storage
  and incremental diffs serialized into a text-friendly representation for transmission.
- **V2 — UTF-8:** an alternative representation using UTF-8 text for stored and transmitted
  change records, avoiding Base64 encoding.

The exact record grammar, storage layout, and encoding details must be specified and tested
before implementation. V1 and V2 should preserve the same synchronization semantics so their
performance can be compared fairly.

## Build environment

The project uses the following toolchain:

- **Poetry** for the Python development environment and dependency management.
- **CMake** for configuring and building the native C library, C tests, and Python extension.
- **scikit-build-core** as the Python PEP 517 backend that invokes CMake.
- **GCC or Clang** for native compilation on Linux and macOS; MSVC is covered by the Windows CI target.
- **CTest** for native C tests and **pytest** for Python binding tests.

See [Build system](docs/build-system.md) and [Contributing](CONTRIBUTING.md) for setup.

## First-time setup

On Ubuntu, install the native tools and Python development headers:

```bash
sudo apt update
sudo apt install -y build-essential cmake ninja-build python3-dev clang-format
```

Then, from the repository root:

```bash
poetry config virtualenvs.in-project true
poetry lock
poetry install --no-root
poetry run python -m pip install --editable . --no-deps
```

Build and test:

```bash
./scripts/build.sh
./scripts/test.sh
```

## Documentation

- [Architecture](docs/architecture.md)
- [V1 and V2](docs/v1-v2.md)
- [Roadmap](docs/roadmap.md)
- [Design decisions](docs/design-decisions.md)
- [Development guide](docs/development.md)
- [Build system](docs/build-system.md)

## Core synchronization flow

1. Receive an update to the JSON state.
2. Identify the changed fields or paths.
3. Assign a new version.
4. Record the changes for that version.
5. Update the current state.
6. Let clients request changes after their known version.
7. Apply changes sequentially on the client.
8. Use a snapshot if the required history is unavailable.

## Scope boundaries

The core engine should remain independent of a particular network transport. SSE or another
transport can consume prepared change records through a separate adapter. Transport integration
is not part of the first implementation milestone.

## Current priorities

1. Complete the build infrastructure and verify it on the supported platforms.
2. Specify the shared synchronization semantics.
3. Define the C module boundaries and ownership rules.
4. Evaluate memory-management options, including the existing arena allocator.
5. Implement and test the V1 baseline.
6. Benchmark V1.
7. Implement V2 using the same semantics.
8. Compare memory, CPU, storage size, and transmitted payload size.

## Important

Do not treat the current conceptual examples or placeholder C types as a complete protocol
specification. Edge cases such as escaping delimiters in paths and values, explicit `null`
versus deletion, arrays, nested objects, version grouping, and atomic update behavior still
require formal decisions.
