#!/usr/bin/env bash
# run_spi_cosim.sh — 一键运行 SPI/QEMU/SystemC 联合仿真
set -u

BASE="$(cd "$(dirname "$0")" && pwd)"
QEMU="C:/msys64/home/Asus/qemu-build/build/qemu-system-arm.exe"
GUEST="$BASE/guest/spi_guest.elf"
LOG="$BASE/logs/spi_cosim.log"

# 自编译的 QEMU 依赖 UCRT64 的 DLL；工具默认 PATH 里是 mingw64，需显式前置。
export PATH=/c/msys64/ucrt64/bin:/usr/bin:/bin:/c/Windows/System32

mkdir -p "$BASE/logs"
echo "[cosim] building SystemC library and guest..."
bash "$BASE/build_lib.sh" > "$BASE/logs/build_lib.log" 2>&1
bash "$BASE/guest/build_guest.sh" > "$BASE/logs/build_guest.log" 2>&1

echo "[cosim] relinking QEMU (only changed objects)"
cd /c/msys64/home/Asus/qemu-build
/c/msys64/ucrt64/bin/ninja.exe -C build qemu-system-arm.exe > "$BASE/logs/qemu_build.log" 2>&1

echo "[cosim] running QEMU + SystemC"
/usr/bin/timeout 90 "$QEMU" -M virt -kernel "$GUEST" \
    -display none -serial none -monitor none > "$LOG" 2>&1

echo "[cosim] -------- guest result --------"
python3 "$BASE/tools/extract_guest.py" "$LOG" "$BASE/logs/guest_output.log"
echo "[cosim] --------------------------------"
echo "[cosim] full log: $LOG"
echo "[cosim] guest text: $BASE/logs/guest_output.log"

if grep -q "ALL TESTS PASSED" "$BASE/logs/guest_output.log" 2>/dev/null; then
    echo "[cosim] RESULT: PASSED"
    exit 0
fi
echo "[cosim] RESULT: FAILED / INCOMPLETE"
exit 1
