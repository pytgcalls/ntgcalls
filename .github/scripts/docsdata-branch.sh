#!/usr/bin/env bash
set -euo pipefail

version="$1"
if [ "$GITHUB_REF_NAME" != "master" ] || [[ "$version" =~ (a|b|rc|\.dev)[0-9]+$ ]]; then
  echo dev
else
  echo master
fi
