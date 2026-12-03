#!/usr/bin/env bash
# build_guest.sh — 编译 QEMU virt 上运行的 SPI 裸机测试程序
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"
cd "$HERE"

arm-none-eabi-gcc -c start.s -o start.o -march=armv7-a
arm-none-eabi-gcc -c main.c  -o main.o  -march=armv7-a -ffreestanding -O2
arm-none-eabi-ld  -T linker.ld start.o main.o -o spi_guest.elf

echo "built: $HERE/spi_guest.elf"
