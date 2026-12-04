#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p public/runtime
docker run --rm -v "$PWD:/project" -w /project debian:trixie-slim bash -ec '
  apt-get -qq update
  apt-get -qy install --no-install-recommends ca-certificates curl e2fsprogs xz-utils
  scripts/build-disk.sh
'
