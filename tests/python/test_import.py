import json_sync


def test_native_extension_imports() -> None:
    assert isinstance(json_sync.__version__, str)
    assert json_sync.__version__


def test_native_version_function() -> None:
    assert json_sync.version() == json_sync.__version__


def test_decoder_is_explicitly_a_placeholder() -> None:
    assert json_sync.decoder_status() == "not_implemented"
