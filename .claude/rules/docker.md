# Docker

## Non-negotiables

1. The client is built and its tests run in Docker. The host needs Docker to build, and nothing else.
2. The game itself runs on the host, never in a container, because it needs the player's screen,
   GPU, sound and input.
3. Every image has an exact version tag. Never `latest`.
4. The build image is the same for every build, so two builds of one commit give the same result.

---

## Build

- One build image per platform, today only Linux x86-64, defined in the repository.
- Every build and test command the skills name runs in that image. `README.md` gives the exact
  command.
- Tests that need the real game (game tests of `testing`) run on the host, never in Docker.
