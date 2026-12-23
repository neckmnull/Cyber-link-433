# Contributing

## Workflow

1. Create a short-lived branch from `main` (`feat/...`, `fix/...`, `docs/...`).
2. Keep pull requests focused and describe protocol/security impact.
3. Update `docs/PROJECT_STATUS.md` when an implemented capability changes.
4. Require at least one reviewer; require a security reviewer for cryptography,
   authentication, storage, packet parsing, radio protocol, and Web API changes.
5. Do not merge code that cannot be tested or whose limitations are undocumented.

## Repository rules

- Never commit private keys, passwords, tokens, device dumps, production IDs, or local
  `secrets.h` files.
- Do not invent cryptographic primitives or protocols. Use reviewed constructions and
  pinned, maintained libraries.
- Treat everything in `docs/design/` as a proposal until status and tests prove it.
- Keep generated build artifacts and machine-specific files out of Git.
- Use safe DOM APIs (`textContent`, element creation) for untrusted message content.
- New packet formats require versioning, bounds checks, authenticated metadata,
  replay handling, and test vectors.

## Required checks before merge

The Phase 0 workflow builds three native ESP-IDF v5.4.1 profiles, compiles synthetic
legacy opt-in, verifies the specific release rejection, and runs host/configuration
and protocol tests. See `docs/PHASE0_BASELINE.md`. Do not add an Arduino compatibility
layer or reintroduce PlatformIO. Every pull request must still state what was
checked and what could not be checked; hardware and protocol tests are not implied
by a successful baseline build. The full target remains:

- formatting/static analysis;
- firmware build from a pinned manifest;
- protocol/unit tests and malformed-packet tests;
- secret scanning;
- frontend linting and XSS-focused tests;
- two-node integration tests for radio protocol changes.