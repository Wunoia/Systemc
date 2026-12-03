// bridge_multi.h — 统一地址解码器（L5 结构 + SPI 窗口，一次设计到位）
#ifndef BRIDGE_MULTI_H
#define BRIDGE_MULTI_H

#include <systemc.h>
#include <tlm.h>
#include <tlm_utils/simple_initiator_socket.h>

/*
 * QEMU 侧只有一个 MMIO 窗口，所有外设共用。
 * 本模块把窗口内的偏移翻译成"某个外设的寄存器偏移"，再转发 TLM 事务。
 * 它自己不实现任何外设逻辑，因此换设备时只需改这张路由表。
 */
class SCBridgeMulti : public sc_module
{
public:
    tlm_utils::simple_initiator_socket<SCBridgeMulti> uart_socket;
    tlm_utils::simple_initiator_socket<SCBridgeMulti> timer_socket;
    tlm_utils::simple_initiator_socket<SCBridgeMulti> gpio_socket;
    tlm_utils::simple_initiator_socket<SCBridgeMulti> spi_socket;

    SC_CTOR(SCBridgeMulti)
        : uart_socket("uart"),
          timer_socket("timer"),
          gpio_socket("gpio"),
          spi_socket("spi")
    {
    }

    void b_transport(tlm::tlm_generic_payload& gp, sc_time& delay);
};

#endif
