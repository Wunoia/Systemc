#!/usr/bin/env bash
# build_lib.sh — 把整个 SystemC 侧编译成 QEMU 链接时使用的 libscbridge.a
# QEMU 的 build.ninja 里硬编码了 ~/joint_sim/systemc_uart/build/libscbridge.a，
# 所以产物必须放到那个路径；改了库的内容后 ninja 会自动重新链接 QEMU。
set -e

BASE="$(cd "$(dirname "$0")" && pwd)"
SRC="$BASE/src"
SPI="$SRC/spi"
OBJ="$BASE/obj"
OUT="$BASE/libscbridge.a"
DEPLOY="/c/msys64/home/Asus/joint_sim/systemc_uart/build/libscbridge.a"

CXX=/c/msys64/ucrt64/bin/g++.exe
AR=/c/msys64/ucrt64/bin/ar.exe
SC_INC=/c/systemc/include

mkdir -p "$OBJ"
# 用数组保存编译参数：仓库路径可能含空格（如 "systemc bridge with qemu"），
# 字符串展开会被拆成多个参数导致 -I 路径失效。SPI 头文件在 src/spi/headfile/。
FLAGS=(-std=c++17 -O2 -DSC_ALLOW_DEPRECATED_IEEE_API
       -I"$SC_INC" -I"$SRC" -I"$SPI" -I"$SPI/headfile")

compile() {
    local f="$1"
    local o="$OBJ/$(basename "${f%.cpp}").o"
    echo "  CXX $f"
    "$CXX" "${FLAGS[@]}" -c "$f" -o "$o"
}

echo "[1/3] 编译 SystemC 侧所有 .cpp"
for f in \
    "$SRC/bridge_multi.cpp" \
    "$SRC/sc_irq_bridge.cpp" \
    "$SRC/uart_module.cpp" \
    "$SRC/timer_module.cpp" \
    "$SRC/gpio_module.cpp" \
    "$SRC/sc_bridge_c.cpp" \
    "$SPI/spi_clk_div_width.cpp" \
    "$SPI/spi_timing_cpol_cpha.cpp" \
    "$SPI/spi_status_gen.cpp" \
    "$SPI/spi_shift_reg.cpp" \
    "$SPI/spi_fifo_cs.cpp" \
    "$SPI/spi_irq_dma.cpp" \
    "$SPI/spi_controller_top.cpp" ; do
    compile "$f"
done

echo "[2/3] 打包静态库"
rm -f "$OUT"
"$AR" rcs "$OUT" "$OBJ"/*.o

echo "[3/3] 部署到 QEMU 链接路径"
cp "$OUT" "$DEPLOY"
echo "done: $DEPLOY"
