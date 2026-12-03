// standalone_test.cpp — 不启动 QEMU，直接调用 extern "C" 桥接口验证 SystemC 侧
// 用途：把"桥/外设是否正常工作"与"QEMU 侧是否正常工作"解耦（L3 3.3 的思想）
#include <cstdio>
#include "sc_bridge.h"

#define W(a, v) sc_bridge_write((a), (v))
#define R(a)    sc_bridge_read((a))
#define STEP(ns) sc_advance_time(ns)

#define SPI(a) (0x3000u + (a))
#define SR      SPI(0x14)
#define RXDR    SPI(0x10)

static void dump(const char* tag, uint32_t v)
{
    std::fprintf(stderr, "[standalone] %-28s = 0x%08X\n", tag, v);
}

int main()
{
    std::fprintf(stderr, "[standalone] init\n");
    sc_bridge_init();

    sc_set_reset(0);
    dump("SR during reset", R(SR));
    dump("SIG during reset", sc_get_spi_signals());
    sc_set_reset(1);
    dump("SR after reset", R(SR));

    W(SPI(0x04), 100);       // BRR
    W(SPI(0x08), 8);         // WIDTH
    W(SPI(0x00), 0x08);      // CR1: clk_en=1
    W(SPI(0x0C), 0x5A);      // TXDR
    dump("SR after TXDR", R(SR));
    dump("SIG after TXDR", sc_get_spi_signals());

    W(SPI(0x00), 0x09);      // start
    dump("SIG after start", sc_get_spi_signals());
    STEP(10000);              // 10 us
    dump("SR after 10us", R(SR));
    dump("RXDR", R(RXDR));
    dump("SIG after 10us", sc_get_spi_signals());

    W(SPI(0x00), 0x08);      // stop
    sc_set_reset(1);
    std::fprintf(stderr, "[standalone] done\n");
    return 0;
}
