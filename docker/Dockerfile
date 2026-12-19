# An x86-64 Linux environment for building and running Rattle
# (https://github.com/anthropics/rattle), which only targets x86-64 Linux.
#
# On an Apple Silicon Mac it runs under emulation. The `mattle` script at the
# root of this repository builds and drives it; see README.md.

FROM ubuntu:24.04

ARG BAZELISK_VERSION=1.27.0
ARG BAZELISK_SHA256=e1508323f347ad1465a887bc5d2bfb91cffc232d11e8e997b623227c6b32fb76
ARG RUSTUP_VERSION=1.28.2
ARG RUSTUP_SHA256=20a06e644b0d9bd2fbdbfd52d42540bdde820ea7df86e92e533c073da0cdd43c

# Rattle's bootstrap needs Bash 4.4+, GNU coreutils 8.31+, gcc, git and network
# access; Bazel needs zip/unzip and Python for some rules.
RUN apt-get update \
 && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends \
      build-essential ca-certificates curl file git less openssh-client \
      python3 sudo time unzip xz-utils zip zstd \
 && rm -rf /var/lib/apt/lists/*

# Extra CA certificates, for networks with an HTTPS-intercepting proxy.
# `MATTLE_CA_CERT=/path/to/ca.pem ./mattle setup` puts one here.
COPY docker/ca/ /usr/local/share/ca-certificates/mattle/
RUN update-ca-certificates

RUN curl -fsSL -o /usr/local/bin/bazel \
      "https://github.com/bazelbuild/bazelisk/releases/download/v${BAZELISK_VERSION}/bazelisk-linux-amd64" \
 && echo "${BAZELISK_SHA256}  /usr/local/bin/bazel" | sha256sum -c - \
 && chmod 755 /usr/local/bin/bazel

RUN curl -fsSL -o /usr/local/bin/rustup-init \
      "https://static.rust-lang.org/rustup/archive/${RUSTUP_VERSION}/x86_64-unknown-linux-gnu/rustup-init" \
 && echo "${RUSTUP_SHA256}  /usr/local/bin/rustup-init" | sha256sum -c - \
 && chmod 755 /usr/local/bin/rustup-init

COPY probe/x86-64-v3-probe.c /usr/local/src/
RUN gcc -O1 -static -o /usr/local/bin/x86-64-v3-probe /usr/local/src/x86-64-v3-probe.c

# A non-root user. Ubuntu's image already has uid 1000 as `ubuntu`; rename it.
RUN usermod -l rattle -d /home/rattle -m ubuntu \
 && groupmod -n rattle ubuntu \
 && echo 'rattle ALL=(ALL) NOPASSWD:ALL' > /etc/sudoers.d/rattle

# Two volumes keep state between runs: the Rattle checkout and its build, and
# caches (Rust toolchains, Cargo, Bazel). The user's project is mounted at /work.
ENV RUSTUP_HOME=/home/rattle/.cache/rustup \
    CARGO_HOME=/home/rattle/.cache/cargo \
    RATTLE_ROOT=/home/rattle/src/rattle \
    LANG=C.UTF-8
ENV PATH=/home/rattle/.cache/cargo/bin:/home/rattle/src/rattle/rattle/build:$PATH

COPY docker/entrypoint.sh /usr/local/bin/mattle-entrypoint
RUN mkdir -p /home/rattle/src /home/rattle/.cache /work \
 && chown -R rattle:rattle /home/rattle /work

USER rattle
WORKDIR /work
ENTRYPOINT ["/usr/local/bin/mattle-entrypoint"]
CMD ["bash"]
