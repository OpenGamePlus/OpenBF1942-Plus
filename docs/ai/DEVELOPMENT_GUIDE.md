# DEVELOPMENT_GUIDE

## Workflow for a new format

1. Survey: extract samples to `out/` (git-ignored) or a scratch dir, inventory structure.
2. Write the reader in `tools/<format>.py` with a synthetic-data test in `tools/test_<format>.py`.
3. Verify locally against every matching file in `<BF1942_DIR>`; record the counts in the spec.
4. Write `docs/formats/<format>.md`; mark anything not verified.
5. Update SYSTEM_SUMMARY and add a PROJECT_MEMORY stage.
6. C++ port (when the engine needs it): module in `engine/`, tests in `engine/test_engine.cpp`, row in boundaries.

## Quality bar

- Tests, engine build without warnings, engine tests and doc checks from the [SYSTEM_SUMMARY commands](SYSTEM_SUMMARY.md#commands) pass; CI (`.github/workflows/ci.yml`) runs the same on every push.
- Game changes: the level sweep still runs clean — `obf_sim` on every level of the three mods (`--play 2 --sim 120`), no errors. A refactor must reproduce `--shot` logs and images exactly (same build flags).

## Before every push

Mandatory, however small the change: the whole documentation is reviewed and brought up to date, in the commits being pushed.

1. List what changes: `git log origin/dev..` and `git diff origin/dev... --stat`.
2. Go through the [doc-sync](#doc-sync) table for each change.
3. Search every document (`git ls-files '*.md' '*.txt' '*.yml'`) for what was true before: names, numbers, options, "not yet", "only", "open". The README and its five translations, SYSTEM_SUMMARY, `boundaries.md`, `roadmap.md`, `debt.md`, the format specs, the packages' `README.txt`, the release notes and the issue form all repeat facts.
4. Correct only what the code or a recorded check confirms; PROJECT_MEMORY's old stages and accepted ADRs stay as they were.
5. `python3 tools/check_docs.py` passes. It finds broken links and, in every text file, personal paths and addresses, not stale claims: it does not replace the reading.

## Commits

- Work goes to the `dev` branch, pull requests too. `main` holds what is released: it moves at a release, by a fast-forward to `dev`; between releases only for documents and issue forms that people need before the next (GitHub shows those of `main`), with the maintainer's yes and nothing else on `dev`.
- Imperative subject, body says why. One topic per commit; code and the docs it affects together.

## Releases

- Version tags `vMAJOR.MINOR.PATCH`; `0.x` until it is stable; the README says how far it is (alpha since v0.6.0) and the number does not.
- Pushing a `v*` tag runs `.github/workflows/release.yml`. On Windows: build, engine tests, then a zip (`obf_mapview.exe`, its DLLs and the MSVC runtime, `play.bat`, `server.bat`, `update.ps1` and `README.txt` from `dist/windows/`, the AGPL text and the third-party licences). On Linux (Ubuntu 22.04, for its old glibc): the same, then a `tar.gz` with the two programs, `play.sh`, `server.sh`, `update.sh` and `README.txt` from `dist/linux/`; SDL2 and libepoxy come from the player's distribution. Once all are built, Android's too, they are attached to a **draft** release with `dist/release-notes.md`. A maintainer reads the draft and publishes it. Run by hand, or by a push to `dev` that touches the engine or the packaging, it builds them as artifacts only.
- The packages' names and inner folder stay as they are: installed versions look for the next one by them (`update.ps1`, `update.sh`).
- On Android: `android/build.sh` with the tag as `OBF_VERSION`, signed with the maintainer's key from the secrets `ANDROID_KEYSTORE` (base64) and `ANDROID_KEY_PASS`. Without them a tag fails: an app signed with another key cannot update the one people have. Run by hand it is signed with a passing key, and does not install over a release.
- To release: run the workflow by hand on `dev` and try its packages, then `git switch main && git merge --ff-only dev`, tag there, and push both.
- The icon changes its colour and nothing else, with a new major version; the maintainer chooses it: `python3 tools/icon.py '#rrggbb'` (v0.x since v0.8.0: `#4b5320`, military green; the next is for v1).
- Before tagging: the quality bar passes, `dist/release-notes.md` matches what the build does and tells only what is new since the last release (each keeps its own on its page), and each package has been tried once on its system with a real install.
- The packages never hold game data; bug reports come through `.github/ISSUE_TEMPLATE/bug_report.yml`, which asks for `play.log` or `server.log` (they carry player names, the second also IP addresses; the template says so).

## Doc-sync

| When you change | Update |
|---|---|
| A format reader | its `docs/formats/*.md`, SYSTEM_SUMMARY contracts |
| Files or folders in the tree | SYSTEM_SUMMARY tree |
| A roadmap step's state | SYSTEM_SUMMARY, `README.md` and its translations |
| A hard rule or stack choice | new ADR, ARCHITECTURE_NOTES, AGENTS.md |
| An engine module or its dependencies | [boundaries.md](../architecture/boundaries.md), SYSTEM_SUMMARY tree, `CMakeLists.txt` |
| An executable's options | its usage text, SYSTEM_SUMMARY commands |
| A risk or open question | `docs/roadmap/debt.md` |
| What a package ships or how it starts | `dist/windows/README.txt`, `dist/linux/README.txt`, `dist/release-notes.md` |
| English README | the five translations (`README.es.md`, `README.pt.md`, `README.fr.md`, `README.de.md`, `README.ru.md`) in the same commit |

## Memory entry template

```
## YYYY-MM-DD — topic
- what changed and why it mattered
- what was rejected
- what is left open
```
