# Build system

## Tool responsibilities

```text
Developer
   |
   v
Poetry environment
   |
   +------ pytest
   |
   +------ pip / PEP 517 frontend
              |
              v
        scikit-build-core
              |
              v
            CMake
              |
              +------ C compiler ------ static C library
              |                       + C tests (CTest)
              |
              +------ CPython headers - Python extension
```

Poetry manages the development environment and development dependencies. It is not
the native C build system and is not the project's packaging backend. scikit-build-core
connects the Python build frontend to CMake using the standard PEP 517 interface.

## Local development

```bash
poetry config virtualenvs.in-project true
poetry lock
poetry install --no-root
poetry run python -m pip install --editable . --no-deps
./scripts/build.sh
./scripts/test.sh
```

For a C-only build without Python development headers:

```bash
BUILD_PYTHON=OFF ./scripts/build.sh
```

## Packaging

Build wheel and source distribution artifacts with:

```bash
poetry run python -m build
```

The release workflow and PyPI Trusted Publishing configuration will be added after the
package metadata, cross-platform wheel matrix, and release policy are finalized.
