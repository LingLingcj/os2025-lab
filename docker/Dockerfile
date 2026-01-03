FROM swr.cn-north-4.myhuaweicloud.com/openeuler-embedded/uniproton:v004 AS base

ARG INSTALL_QEMU=1

RUN set -eux; \
    if command -v dnf >/dev/null 2>&1; then pm="dnf"; \
    elif command -v yum >/dev/null 2>&1; then pm="yum"; \
    else echo "No dnf/yum found; cannot install packages automatically" >&2; exit 1; fi; \
    if [ "$INSTALL_QEMU" = "1" ]; then \
      $pm -y install --setopt=install_weak_deps=False --setopt=tsflags=nodocs qemu-system-aarch64 \
        || $pm -y install --setopt=install_weak_deps=False --setopt=tsflags=nodocs qemu; \
      command -v qemu-system-aarch64; \
    fi; \
    $pm clean all; \
    rm -rf /var/cache/dnf /var/cache/yum

FROM base AS builder
WORKDIR /workspace
COPY . /workspace

ARG FETCH_TOOLCHAIN=0
ARG TOOLCHAIN_URL="https://armkeil.blob.core.windows.net/developer/Files/downloads/gnu/13.2.rel1/binrel/arm-gnu-toolchain-13.2.rel1-x86_64-aarch64-none-elf.tar.xz"
ARG TOOLCHAIN_PREFIX="/opt/aarch64-none-elf"

RUN set -eux; \
    if ! command -v aarch64-none-elf-gcc >/dev/null 2>&1; then \
      tc=""; \
      for base_dir in /opt /usr/local /home; do \
        tc="$(find "$base_dir" -maxdepth 6 -type f -name aarch64-none-elf-gcc -print -quit 2>/dev/null || true)"; \
        [ -n "$tc" ] && break; \
      done; \
      if [ -n "$tc" ]; then \
        tc_root="$(cd "$(dirname "$tc")/.." && pwd)"; \
        ln -sfn "$tc_root" "$TOOLCHAIN_PREFIX"; \
      elif [ "$FETCH_TOOLCHAIN" = "1" ]; then \
        if command -v dnf >/dev/null 2>&1; then pm="dnf"; \
        elif command -v yum >/dev/null 2>&1; then pm="yum"; \
        else echo "No dnf/yum found; cannot fetch toolchain automatically" >&2; exit 1; fi; \
        $pm -y install --setopt=install_weak_deps=False --setopt=tsflags=nodocs ca-certificates curl tar xz; \
        mkdir -p /opt; \
        curl -fsSL "$TOOLCHAIN_URL" -o /tmp/toolchain.tar.xz; \
        tar -xJf /tmp/toolchain.tar.xz -C /opt; \
        rm -f /tmp/toolchain.tar.xz; \
        found=""; \
        for d in /opt/*aarch64-none-elf*; do \
          if [ -d "$d" ] && [ -x "$d/bin/aarch64-none-elf-gcc" ]; then found="$d"; break; fi; \
        done; \
        [ -n "$found" ] || (echo "Toolchain extracted but not found under /opt" >&2; exit 1); \
        ln -sfn "$found" "$TOOLCHAIN_PREFIX"; \
        $pm clean all; \
        rm -rf /var/cache/dnf /var/cache/yum; \
      else \
        echo "aarch64-none-elf-gcc not found in base image; rebuild with --build-arg FETCH_TOOLCHAIN=1 or ensure toolchain is present" >&2; \
        exit 1; \
      fi; \
    fi; \
    export TOOLCHAIN_PATH="$TOOLCHAIN_PREFIX"; \
    export PATH="$TOOLCHAIN_PREFIX/bin:$PATH"; \
    aarch64-none-elf-gcc --version; \
    for lab in lab1 lab2 lab4 lab5 lab6 lab7 lab8 lab10; do \
      (cd "/workspace/$lab" && sh ./makeMiniEuler.sh); \
    done

FROM base AS demo
WORKDIR /workspace
COPY --from=builder /workspace /workspace

RUN printf '%s\n' '#!/bin/sh' 'exec bash /workspace/tools/oslab "$@"' > /usr/local/bin/oslab \
    && chmod +x /usr/local/bin/oslab

ENTRYPOINT ["bash", "/workspace/docker/entrypoint.sh"]

FROM base AS full
WORKDIR /workspace
COPY . /workspace

RUN printf '%s\n' '#!/bin/sh' 'exec bash /workspace/tools/oslab "$@"' > /usr/local/bin/oslab \
    && chmod +x /usr/local/bin/oslab

ENTRYPOINT ["bash", "/workspace/docker/entrypoint.sh"]
