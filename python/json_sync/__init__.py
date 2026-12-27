"""Python package for the native JSON Sync Engine."""

from ._core import decoder_status, version

__all__ = ["decoder_status", "version"]
__version__ = version()
