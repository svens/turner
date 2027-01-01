# AGENTS.md

See README.md for project overview and directory structure, and STYLE.md for source formatting.

## Build & Test

- Run `ninja help` to discover available targets
- During the edit/build/test loop, use `ninja --quiet smoke` for fast feedback
- Only run `ninja all tidy sanitize` once smoke is passing
- `ninja <target>` is the single entry point for builds and tests; invoke it as-is, never bypass it by running its steps directly. If an `<target>` breaks during other work, stop and notify the developer. Modify a target only when fixing it is the task.
- Exception: after a build, run `turner-server_e2e` from the build directory directly to select cases, e.g. `turner-server_e2e binding tcp`

## Coverage

After smoke passes, run `ninja coverage` and work through the printed misses.

1. Close a `functional` miss with a scenario in `app/server_test` or propose removing the code; never with a unit test.
2. Explicitly instantiate every class template of `turner/server` in `app/server_test/server.cpp`; otherwise its
   uncalled members are not reported.
3. Close an `e2e` miss with a case in `app/server_e2e`.
4. Add `LCOV_EXCL` markers only with the developer's approval.
