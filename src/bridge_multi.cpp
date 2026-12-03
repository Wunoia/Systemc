// bridge_multi.cpp — 统一地址解码 / TLM 事务路由
#include "bridge_multi.h"
#include <cstdio>

/*
 * 地址规划（窗口基地址 0x090C0000，窗口大小 0x4000）
 *   0x0000 ~ 0x0FFF  UART   → 原样转发
 *   0x1000 ~ 0x1FFF  Timer  → 地址减 0x1000
 *   0x2000 ~ 0x2FFF  GPIO   → 地址减 0x2000
 *   0x3000 ~ 0x3FEF  SPI    → 地址减 0x3000
 *   0x3FF0 ~ 0x3FFF         桥接控制寄存器，由 QEMU 设备直接处理，不会到达这里
 */
void SCBridgeMulti::b_transport(tlm::tlm_generic_payload& gp, sc_time& delay)
{
    const uint64_t addr = gp.get_address();

    if (addr < 0x1000) {
        gp.set_address(addr);
        uart_socket->b_transport(gp, delay);
    } else if (addr < 0x2000) {
        gp.set_address(addr - 0x1000);
        timer_socket->b_transport(gp, delay);
    } else if (addr < 0x3000) {
        gp.set_address(addr - 0x2000);
        gpio_socket->b_transport(gp, delay);
    } else if (addr < 0x3FF0) {
        gp.set_address(addr - 0x3000);
        spi_socket->b_transport(gp, delay);
    } else {
        gp.set_response_status(tlm::TLM_ADDRESS_ERROR_RESPONSE);
        std::fprintf(stderr, "[Bridge] ADDRESS ERROR: 0x%llx\n",
                     (unsigned long long)addr);
    }
}
