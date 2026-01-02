#!/bin/bash
# Lab5 QEMU 启动脚本
# 注意：必须使用 gic-version=3 来启用 GICv3 支持

qemu-system-aarch64 \
    -machine virt,gic-version=3 \
    -m 1024M \
    -cpu cortex-a53 \
    -nographic \
    -kernel build/miniEuler.elf \
    -s
