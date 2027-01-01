#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
set -euo pipefail
umask 077
mkdir -p private
mkdir private/stock
cd private/stock

fetch() {
    local ref="ghcr.io/guilhem/medianav-system@sha256:$1"
    if [[ -n ${GITHUB_ACTIONS:-} ]]; then
        printf '%s' "$GH_TOKEN" | oras blob fetch -u "$GITHUB_ACTOR" --password-stdin "$ref" -o "$2"
    else
        oras blob fetch "$ref" -o "$2"
    fi
    echo "$1  $2" | sha256sum -c
}

fetch 89f0c8d5e5b3b58a49c7a16938c892c6293312299bc16c209962febba135cbc2 retro.tar.xz
if [[ ${1:-} != --compiler-only ]]; then
    fetch 1879fab00dcb91e7568edee4de6ae21efff2fa58a4716c2934588f1f16880746 stock.tar.gz
    tar -xzf stock.tar.gz
fi
