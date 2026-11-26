# Contributing

The code is proprietary (see LICENSE). Contributions are accepted only under a written agreement with GVB Tech Solutions.

For maintainers:
- C++20, GCC 11 on Rocky Linux 9. Core headers stay Qt-free.
- Every change builds and passes `ctest` (suites `sigan` and `sigan_live` for SigAn).
- Add or update a test with every behaviour change; mock instruments go in `analyzer/include/sigan/live/mock_scope.hpp`.
- Update `docs/sigan/CHANGELOG.md`.
