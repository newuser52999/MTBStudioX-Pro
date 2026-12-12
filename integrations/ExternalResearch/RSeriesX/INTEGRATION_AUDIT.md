# r-seriesx source review — MTBStudioX Pro
Date: 2026-12-12
Source: https://github.com/r-seriesx
Research-only. No third-party packages or code copied into MTBStudioX Pro.

## Candidate repositories
1. https://github.com/r-seriesx/jt-harness-plugin — MIT, Copyright 2026 Terry Chen. Software delivery and PR review procedure, review-size gate. **Good reference for build/test provenance**, but external Codex and CodeRabbit requirements are not suitable as mandatory local/offline product dependencies. Borrow concepts only: explicit test records, changed-path coverage, accurate review state, source-to-result traceability. Do not install unrequested plugin.
2. https://github.com/r-seriesx/higgsfield-plugin — MIT repo, wrapping official Higgsfield remote MCP and CLI skills for image/video/3D/audio. **Optional online integration only**, OFF by default. Separate OAuth and CLI credentials, model and generation charges, data-upload approval and provenance. Do not silently transmit user assets. Vendored skills' upstream revision is not established per README; review all installs and scripts before adoption.
3. https://github.com/r-seriesx/woodpecker-ci-plugin — MIT, optional Woodpecker CI API integration, needs self-hosted or configured Woodpecker server and token; Bun runtime. Not suitable for mandatory application startup or core offline operation. Can inform separate CI adapter in developer workflow.
4. https://github.com/r-seriesx/merge-gate-demo — demonstration only, README describes 'merge gate simulation'; root LICENSE not found during inspection. No candidate production code identified.

## Recommendation
Keep WindowsNext build, unit testing and local-first toolchain independent. Prioritize CMake/CTest verification and optional GitHub Actions workflow first; consider optional code review evidence logger later. Treat Higgsfield as separately configurable online service; do not claim bundled inference or local-first. For all candidate code reuse, check transitively bundled licenses and preserve required notices.

## Verified state
GitHub read of repository catalog and README/LICENSE completed for candidate repos; no clone/build/runtime test, installation or CI run performed. Xbox target support cannot be inferred from the organisation name.
