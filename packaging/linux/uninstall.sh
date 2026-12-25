#!/usr/bin/env bash
set -euo pipefail

SYSTEM_MODE=0
PURGE=0
INSTALL_DIR="${INSTALL_DIR:-$HOME/.local/bin}"
CONFIG_DIR="${CONFIG_DIR:-$HOME/.config/nflow}"

for arg in "$@"; do
  case "$arg" in
    --system) SYSTEM_MODE=1 ;;
    --purge) PURGE=1 ;;
  esac
done

if [[ "$SYSTEM_MODE" -eq 1 ]]; then
  if command -v systemctl >/dev/null 2>&1; then
    sudo systemctl disable --now nflowd.service 2>/dev/null || true
    sudo rm -f /etc/systemd/system/nflowd.service
    sudo systemctl daemon-reload
  fi
  sudo rm -f /usr/local/bin/nflowd /usr/local/bin/nflow-cli /usr/local/bin/nflow-mcp /usr/local/bin/nflow-studio
  [[ "$PURGE" -eq 1 ]] && sudo rm -rf /etc/nflow
  echo "Uninstalled system nflowd."
else
  rm -f "$INSTALL_DIR/nflowd" "$INSTALL_DIR/nflow-cli" "$INSTALL_DIR/nflow-mcp" "$INSTALL_DIR/nflow-studio"
  [[ "$PURGE" -eq 1 ]] && rm -rf "$CONFIG_DIR"
  echo "Uninstalled user nflowd from $INSTALL_DIR."
fi
