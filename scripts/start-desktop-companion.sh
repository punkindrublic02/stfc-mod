#!/bin/bash
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
command -v node >/dev/null 2>&1 || { echo "The optional browser companion needs Node.js 20 or later." >&2; exit 1; }
node -e 'if (Number(process.versions.node.split(".")[0]) < 20) { console.error("Node.js 20 or later is required."); process.exit(1); }'
echo "Open http://127.0.0.1:8788 in your browser. Keep this terminal open; Control-C stops the companion."
exec node "$ROOT/desktop/server.mjs"
