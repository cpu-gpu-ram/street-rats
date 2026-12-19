#!/usr/bin/env bash
# Run ONCE on the laptop that has the release key. It stores the key in GitHub as two encrypted Actions secrets,
# so the cloud builds (.github/workflows/android.yml) sign APKs with the real key and updates install normally.
#
#   android/upload-key-to-github.sh
#
# Needs the GitHub CLI logged in (gh auth login). The key never goes into the repo or the logs; GitHub encrypts
# secrets and only the workflow can read them. If the key ever leaks, anyone could sign updates in your name,
# so keep the laptop copy safe too.
set -euo pipefail
KEYDIR=$HOME/.config/street-rats
REPO=cpu-gpu-ram/street-rats
[ -f "$KEYDIR/release.keystore" ] && [ -f "$KEYDIR/keystore.pass" ] || { echo "No key in $KEYDIR (run this on the laptop that signs releases)" >&2; exit 1; }
base64 -w0 "$KEYDIR/release.keystore" | gh secret set RELEASE_KEYSTORE_B64 -R "$REPO"
gh secret set RELEASE_KEYSTORE_PASS -R "$REPO" < "$KEYDIR/keystore.pass"
echo "Done. Next cloud build of $REPO is signed with your real key."
echo "To rebuild now: gh workflow run android.yml -R $REPO"
