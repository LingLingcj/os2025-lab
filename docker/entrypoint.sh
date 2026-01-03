#!/usr/bin/env bash
set -euo pipefail

cd /workspace
export OSLAB_IN_CONTAINER=1

if [[ -z "${TOOLCHAIN_PATH:-}" ]]; then
  for candidate in \
    /opt/aarch64-none-elf \
    /opt/*aarch64-none-elf* \
    /usr/local/*aarch64-none-elf* \
    /home/*aarch64-none-elf*; do
    if [[ -x "$candidate/bin/aarch64-none-elf-gcc" ]]; then
      export TOOLCHAIN_PATH="$candidate"
      break
    fi
  done
fi

if [[ -n "${TOOLCHAIN_PATH:-}" && -d "$TOOLCHAIN_PATH/bin" ]]; then
  export PATH="$TOOLCHAIN_PATH/bin:$PATH"
fi

if [[ "$#" -gt 0 ]]; then
  exec "$@"
fi

if [[ "${OSLAB_NO_MENU:-}" == "1" ]]; then
  exec bash
fi

cat <<'EOF'
os2025-lab container is ready.

Quick start:
  oslab list
  oslab demo lab7
  oslab demo all

Quit QEMU: Ctrl-a then x
EOF

exec oslab menu
