# The build image of the client for Linux x86-64. Packages come from one dated Debian snapshot, so two
# builds of one commit use the same compiler and libraries.
FROM debian:bookworm-20241202-slim

RUN printf 'Types: deb\nURIs: http://snapshot.debian.org/archive/debian/20241202T000000Z\nSuites: bookworm bookworm-updates\nComponents: main\nCheck-Valid-Until: no\n' \
      > /etc/apt/sources.list.d/debian.sources \
 && apt-get -o Acquire::Retries=5 update \
 && apt-get install -y --no-install-recommends \
      cmake ninja-build g++ libgtest-dev zlib1g-dev clang-format-14 clang-tidy-14 ca-certificates git \
 && rm -rf /var/lib/apt/lists/*
