## What changes

<!-- One or two sentences. Link the issue it closes, if any: "Closes #123". -->

## Why

<!-- The problem this solves, or the scenario it improves. -->

## How it was tested

<!-- Commands you ran and their result, for example "make test: 59 bien, 0 mal". -->

## Checklist

- [ ] `make test` passes (`mingw32-make test` on Windows).
- [ ] New or changed behaviour has a test in `software/test/pruebas.c`.
- [ ] No new compiler warnings with `-Wall -Wextra`.
- [ ] If QNX code changed: `make -C software QNX=1 imagen` builds without warnings, or I said below that I could not try it.
- [ ] If a scenario, a message type or a figure changed: README, `docs/` and `software/src/vuelo.c` still agree.
- [ ] No keys, tokens, personal paths, QNX images (`*.ifs`), object files or executables are included.
- [ ] The change is compatible with [ETHICAL-USE.md](../ETHICAL-USE.md).
