#!/bin/bash
# Runs inside the container before every command.
set -euo pipefail

# Docker creates a new named volume owned by root; hand it to our user.
for dir in /home/rattle/src /home/rattle/.cache; do
  [ -O "$dir" ] || sudo chown rattle:rattle "$dir"
done

# Install rustup into the cache volume once. Toolchains come later, from the
# rust-toolchain.toml files in Rattle's checkout.
if [ ! -x "$CARGO_HOME/bin/rustup" ]; then
  rustup-init -y --quiet --no-modify-path --profile minimal --default-toolchain none > /dev/null
fi

exec "$@"
