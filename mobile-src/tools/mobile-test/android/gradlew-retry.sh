#!/usr/bin/env bash
# Runs ./gradlew "$@", retrying only when a download failed: a Maven
# dependency (Maven Central rate-limits shared CI addresses with HTTP 429) or
# an Android SDK component (InstallFailedException, usually a corrupt archive).
# A retry keeps what was already downloaded.
set -uo pipefail

log="$(mktemp)"
for attempt in 1 2 3; do
  ./gradlew "$@" 2>&1 | tee "$log"
  status="${PIPESTATUS[0]}"
  if [ "$status" -eq 0 ] || [ "$attempt" -eq 3 ] \
    || ! grep -qE 'Could not GET|InstallFailedException' "$log"; then
    exit "$status"
  fi
  echo "::warning::Gradle download failed (attempt ${attempt}/3), retrying in $((attempt * 60))s"
  # Discard a partial SDK component download.
  rm -rf "${ANDROID_HOME:-${ANDROID_SDK_ROOT:-/nonexistent}}/.temp"
  sleep $((attempt * 60))
done
