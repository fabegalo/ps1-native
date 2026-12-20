# ps1-native

Read the current request, git status and STATUS.md. Communicate with the maintainer in Portuguese. Use main and English Conventional Commits. Check the actual origin and remote main before any authorized push. Never force, tag or publish releases without a request.

Follow the Native Projects architecture used by x360-native. Keep the management launcher, content catalog, offline native preparation, compatibility runtime, Original and Native GPU modes, original system and games, and host session supervisor distinct. Use the PS1's R3000A, GTE, GPU, DMA, CD-ROM, MDEC, SPU, SIO and real device behavior. Preserve one console and memory-card state across the original BIOS menu, disc boot and reset. Keep services such as RetroAchievements optional in the host.

Prefer generic fixes. No title dispatch tables, title patches, fake menus or hidden interpreter fallback. Report unsupported code explicitly. Validate with an independent control, compare performance under equivalent conditions, and distinguish preparation, execution and gameplay. Consult primary evidence before changing hardware behavior. Record only durable results in STATUS.md.

Build for the installed product. Keep dependencies declared and paths portable. Use incremental builds and focused tests by default. Check a clean install only when packaging, dependencies or first-run behavior changes, and before release. Reuse equivalent CI evidence for the same revision.

Proceed autonomously with incremental implementation. Ask the maintainer before large architecture changes such as adopting the execution backend. Preserve local content, personal state, licensing and existing work. Never commit games, BIOS, private captures, generated game translations, credentials or saves. Use original or licensed sources, respect third-party terms and keep builds and traces bounded.
