#!/usr/bin/env bash
set -euo pipefail
INSTALL_DIR="${INSTALL_DIR:-$HOME/.local/bin}"
mkdir -p "$INSTALL_DIR"
cp -f nflowd nflow-cli "$INSTALL_DIR/"
chmod +x "$INSTALL_DIR/nflowd" "$INSTALL_DIR/nflow-cli"
echo "Installed nflowd and nflow-cli to $INSTALL_DIR"
