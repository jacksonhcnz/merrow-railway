#!/bin/sh
# Builds with devkitPro's official Docker image, so nothing else needs installing.
cd "$(dirname "$0")" && exec docker run --rm -u "$(id -u):$(id -g)" -v "$PWD":/src -w /src devkitpro/devkitarm make "$@"
