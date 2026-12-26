#!/usr/bin/env bash
set -euo pipefail

SYSTEM_MODE=0
INSTALL_DIR="${INSTALL_DIR:-$HOME/.local/bin}"
CONFIG_DIR="${CONFIG_DIR:-$HOME/.config/nflow}"
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT_DIR="$(cd "$SCRIPT_DIR/.." && pwd)"

for arg in "$@"; do
  case "$arg" in
    --system) SYSTEM_MODE=1 ;;
    -h|--help)
      echo "Usage: $0 [--system]"
      echo "  default   Install nflowd, nflow-cli, nflow-mcp (and nflow-studio if present) to ~/.local/bin"
      echo "  --system  Install to /usr/local/bin and enable systemd nflowd.service (requires sudo)"
      exit 0
      ;;
  esac
done

BIN_SRC="$ROOT_DIR"
if [[ ! -x "$BIN_SRC/nflowd" && -x "$SCRIPT_DIR/nflowd" ]]; then
  BIN_SRC="$SCRIPT_DIR"
fi
if [[ ! -x "$BIN_SRC/nflowd" ]]; then
  echo "Error: nflowd binary not found in $ROOT_DIR or $SCRIPT_DIR" >&2
  exit 1
fi

if [[ "$SYSTEM_MODE" -eq 1 ]]; then
  sudo install -m 0755 "$BIN_SRC/nflowd" /usr/local/bin/nflowd
  [[ -x "$BIN_SRC/nflow-cli" ]] && sudo install -m 0755 "$BIN_SRC/nflow-cli" /usr/local/bin/nflow-cli
  [[ -x "$BIN_SRC/nflow-mcp" ]] && sudo install -m 0755 "$BIN_SRC/nflow-mcp" /usr/local/bin/nflow-mcp
  [[ -x "$BIN_SRC/nflow-studio" ]] && sudo install -m 0755 "$BIN_SRC/nflow-studio" /usr/local/bin/nflow-studio
  sudo mkdir -p /etc/nflow
  if [[ ! -f /etc/nflow/providers.conf && -f "$ROOT_DIR/providers.conf.example" ]]; then
    sudo cp "$ROOT_DIR/providers.conf.example" /etc/nflow/providers.conf
  fi
  if [[ -x /usr/local/bin/nflow-mcp && ! -f /etc/nflow/mcp.json ]]; then
    sudo tee /etc/nflow/mcp.json >/dev/null <<'EOF'
{
  "mcpServers": {
    "nflow": {
      "command": "/usr/local/bin/nflow-mcp",
      "args": ["--url", "http://127.0.0.1:8787"]
    }
  }
}
EOF
    echo "MCP config generated: /etc/nflow/mcp.json"
  fi
  if [[ -f "$ROOT_DIR/nflowd.service" ]]; then
    sudo install -m 0644 "$ROOT_DIR/nflowd.service" /etc/systemd/system/nflowd.service
    sudo systemctl daemon-reload
    sudo systemctl enable --now nflowd.service
    echo "Installed and started systemd service: nflowd.service"
  fi
else
  mkdir -p "$INSTALL_DIR" "$CONFIG_DIR"
  install -m 0755 "$BIN_SRC/nflowd" "$INSTALL_DIR/nflowd"
  [[ -x "$BIN_SRC/nflow-cli" ]] && install -m 0755 "$BIN_SRC/nflow-cli" "$INSTALL_DIR/nflow-cli"
  [[ -x "$BIN_SRC/nflow-mcp" ]] && install -m 0755 "$BIN_SRC/nflow-mcp" "$INSTALL_DIR/nflow-mcp"
  [[ -x "$BIN_SRC/nflow-studio" ]] && install -m 0755 "$BIN_SRC/nflow-studio" "$INSTALL_DIR/nflow-studio"
  if [[ ! -f "$CONFIG_DIR/providers.conf" && -f "$ROOT_DIR/providers.conf.example" ]]; then
    cp "$ROOT_DIR/providers.conf.example" "$CONFIG_DIR/providers.conf"
  fi
  if [[ -x "$INSTALL_DIR/nflow-mcp" && ! -f "$CONFIG_DIR/mcp.json" ]]; then
    cat > "$CONFIG_DIR/mcp.json" <<EOF
{
  "mcpServers": {
    "nflow": {
      "command": "$INSTALL_DIR/nflow-mcp",
      "args": ["--url", "http://127.0.0.1:8787"]
    }
  }
}
EOF
    echo "MCP config generated: $CONFIG_DIR/mcp.json"
  fi
  echo "Installed nflowd, nflow-cli, nflow-mcp to $INSTALL_DIR"
  echo "Config template: $CONFIG_DIR/providers.conf"
  case ":$PATH:" in
    *":$INSTALL_DIR:"*) ;;
    *) echo "Tip: add '$INSTALL_DIR' to your PATH in ~/.bashrc or ~/.zshrc" ;;
  esac
fi
