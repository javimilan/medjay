# Contributing to MedJay

Thank you for your interest. MedJay is a hackathon project of four people, built for the QNX Global Hackathon 2026. Issues, ideas and pull requests are welcome, in English or Spanish.

By taking part you agree to follow the [Code of Conduct](CODE_OF_CONDUCT.md) and the [ethical use terms](ETHICAL-USE.md). Contributions that move the project towards weapons or targeting will be closed.

## Before you start

- **Bugs and ideas:** open an issue with the templates. Search first; someone may already be on it.
- **Security problems:** do not open a public issue. Follow [SECURITY.md](SECURITY.md).
- **Large changes:** open an issue first to agree on the approach. Design figures (weights, power, range) come from calculations; a change to them needs the calculation.

## How the repository is organised

| Folder | Notes |
|---|---|
| `software/` | Flight software in C11. Portable pieces in `src/`, one QNX process per file in `qnx/`, tests in `test/` |
| `estacion/` | Ground station bridge (Python) and page |
| `web/` | Public website, static HTML and CSS, deployed to Cloudflare Pages |
| `docs/` | Architecture, QNX evidence, codelab, scenarios |
| `tools/` | Link checker and the team's sync script |

The team develops `software/` and `estacion/` in a private working repository and copies them here with `tools/sync-from-private.sh` before each release. Pull requests against those folders are still welcome: a maintainer applies them to the working repository so they are not overwritten by the next sync.

## Building and testing

You need GCC and GNU Make. On Windows, use WinLibs GCC from Git Bash and type `mingw32-make` instead of `make`.

```sh
make test        # build and run the 58 tests
make sim         # run the 24 scenarios
make links       # check local links in web/ (needs Node.js)
```

If you have the QNX SDP 8.0:

```sh
source <sdp>/qnxsdp-env.sh
make -C software QNX=1 imagen     # must build without warnings
```

The full walkthrough, including QEMU, is in [docs/CODELAB.md](docs/CODELAB.md).

## Rules for code changes

1. **Tests must pass.** `make test` prints `58 bien, 0 mal` (or more, if you add tests). CI runs it on Ubuntu for every pull request.
2. **Add a test for every behaviour you change** in `software/test/pruebas.c`, with the `COMPRUEBA(condition, "description")` macro.
3. **Keep pieces portable.** Code in `software/src/` must build with `gcc -std=c11` on the PC and with `qcc` on QNX. QNX-only calls go in `software/qnx/` or `src/bus_qnx.c`.
4. **Pieces talk only through the bus.** No direct calls between pieces. New message types go in `include/mensajes.h` and their subscribers in `src/rutas.c`.
5. **No warnings** with `-Wall -Wextra`, on GCC and on `qcc`.
6. **Style:** C11, 4 spaces, braces as in the surrounding code. Existing identifiers and comments are in Spanish; new code may use either language, but keep one language per file.
7. **Design numbers:** if you change a figure of the airframe (power, battery, mass), change it in `software/src/vuelo.c` (`PERFIL_ALA_FURTIVA`) and in the README.
8. **No secrets and no proprietary binaries.** Do not commit keys, tokens, QNX boot images (`*.ifs`), object files or executables. The keys in `software/src/claves.c` are public demo keys and must stay that way.

## Pull requests

- One topic per pull request, with a short description of what changes and why.
- Fill in the checklist in the pull request template.
- Commit messages: a short summary line in the imperative, in English or Spanish, like the existing history.
- By contributing, you agree that your contribution is licensed under the [Apache License 2.0](LICENSE).
