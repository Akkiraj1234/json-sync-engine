# Integration tests

Integration tests will exercise the public C API and Python bindings together.
There are intentionally no synchronization behavior tests yet: the protocol and
transactional semantics must be finalized before those tests are written.
