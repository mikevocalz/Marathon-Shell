#!/usr/bin/env bash
set -euo pipefail

# Install focused upstream Margelo skills into this repository.
# No runtime npm dependencies are added by this command.
npx --yes skills add margelo/react-native-skills \
  --skill build-nitro-modules \
  --skill cpp \
  --skill api-design \
  --skill kotlin \
  --skill swift
