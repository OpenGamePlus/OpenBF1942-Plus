# ARCHITECTURE_NOTES

## Must

- Treat archive contents as untrusted input: validate sizes, refuse path escapes (`rfa.safe_path`).
- Keep each format's reference implementation in `tools/` and its spec in `docs/formats/`.
- Use synthetic data in tests (Python `unittest`, C++ `test_engine`).
- Port a format to C++ only after its Python reference and spec exist; keep both in sync.
- Tools build on each other one way: `rfa` ← `conscript` (VFS) ← the format readers ([boundaries.md](../architecture/boundaries.md)).
- Review all the documentation before every push ([how](DEVELOPMENT_GUIDE.md#before-every-push)).

## Must not

- Commit game data or personal paths ([ADR 0001](../architecture/adr/0001-no-game-data.md)).
- Add third-party Python dependencies to `tools/` ([ADR 0002](../architecture/adr/0002-python-tools-cpp-engine.md)).
- Abort on unknown `.con` lines: retail scripts contain junk.

## Irreversible decisions

| Decision | ADR |
|---|---|
| No game data, read the user's install | [0001](../architecture/adr/0001-no-game-data.md) |
| Python tools, C++ engine | [0002](../architecture/adr/0002-python-tools-cpp-engine.md) |
| SDL2 + OpenGL 3.3 (ES 3.0 with `--gles`) + epoxy, CPU texture decoding | [0003](../architecture/adr/0003-engine-stack.md) |
| Jolt for rigid bodies; vehicle parts as our forces | [0004](../architecture/adr/0004-jolt-physics.md) |
| Network compatibility with original clients and servers; fidelity required | [0005](../architecture/adr/0005-network-compatibility.md) |
| SDL2 audio device, our own mixer | [0006](../architecture/adr/0006-audio.md) |
| Our own thin UDP socket layer, no networking library | [0007](../architecture/adr/0007-udp-sockets.md) |

Module rules and allowed dependencies: [boundaries.md](../architecture/boundaries.md).
