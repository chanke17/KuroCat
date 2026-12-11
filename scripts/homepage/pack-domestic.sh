#!/usr/bin/env bash
# Package the static KuroCat homepage (homepage/) into a clean deployment tarball
# for the Beijing Alibaba Cloud Linux 4 Nginx origin.
# Excludes GitHub-Pages-only CNAME and macOS metadata files.

set -euo pipefail

ROOT_DIR="$(cd "$(dirname "$0")/../.." && pwd)"
STAMP="${1:-$(date +%Y%m%d)}"
OUT_DIR="${ROOT_DIR}/dist"
ARCHIVE_NAME="kurocat-homepage-domestic-${STAMP}.tar.gz"
ARCHIVE_PATH="${OUT_DIR}/${ARCHIVE_NAME}"
SHA_PATH="${ARCHIVE_PATH}.sha256"

mkdir -p "${OUT_DIR}"

COPYFILE_DISABLE=1 tar \
  --exclude='CNAME' \
  --exclude='.DS_Store' \
  --exclude='._*' \
  -czf "${ARCHIVE_PATH}" \
  -C "${ROOT_DIR}/homepage" \
  .

if command -v shasum >/dev/null 2>&1; then
  (cd "${OUT_DIR}" && shasum -a 256 "${ARCHIVE_NAME}" > "${SHA_PATH}")
else
  (cd "${OUT_DIR}" && sha256sum "${ARCHIVE_NAME}" > "${SHA_PATH}")
fi

echo "Created: ${ARCHIVE_PATH}"
cat "${SHA_PATH}"
