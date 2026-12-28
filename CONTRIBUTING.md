# Contributing to BlueBird

Build from the repository root on Linux with a C17 compiler, GNU Make,
pkg-config and OpenSSL development headers. For Ubuntu, install
`build-essential pkg-config libssl-dev`. Git is needed for development
version information.

Create a topic branch from up-to-date `dev`. Reproduce the issue, add a
focused regression case and run `make test`. Network tests require loopback
access. Use `make test-selfhosted` for the BlueBird tests and `make docs-test`
for executable examples. Include the issue number, test results and any
platform limitations in the pull request.

Target `dev` and wait for checks to pass. Coordinate language semantics and
native ABI revisions with the maintainer before implementation. Promotion
from `dev` to `master` requires a separate release PR and maintainer approval.
For sensitive reports follow the [reporting instructions](SECURITY.md).
