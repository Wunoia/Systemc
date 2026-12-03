// uart_module.h — SystemC UART 虚拟外设
// 注意：这是 PL011 风格的简化寄存器模型，并非完整 PL011 实现
// 仅保留教学所需的最小寄存器子集（DR/FR/CR）
#ifndef UART_MODULE_H
#define UART_MODULE_H

#include <systemc.h>
#include <tlm.h>
#include <tlm_utils/simple_target_socket.h>
#include <iostream>
#include <cstring>

// 寄存器偏移
#define UARTDR_OFFSET   0x00  // 数据寄存器
#define UARTFR_OFFSET   0x04  // 标志寄存器
#define UARTCR_OFFSET   0x18  // 控制寄存器

// UARTFR 位定义
#define TXFF_BIT  (1 << 5)  // 发送缓冲满
#define RXFE_BIT  (1 << 4)  // 接收缓冲空

SC_MODULE(UartDevice) {
public:
    tlm_utils::simple_target_socket<UartDevice> socket;

    UartDevice(sc_module_name name);

private:
    uint32_t m_dr;  // 数据寄存器
    uint32_t m_fr;  // 标志寄存器
    uint32_t m_cr;  // 控制寄存器

    void b_transport(tlm::tlm_generic_payload& gp, sc_time& delay);
};

#endif