// uart_module.cpp
#include "uart_module.h"

#include <cstdio>
UartDevice::UartDevice(sc_module_name name)
    : sc_module(name), socket("socket"), m_dr(0), m_fr(0), m_cr(0) {
    socket.register_b_transport(this, &UartDevice::b_transport);
    m_fr = RXFE_BIT;  // 初始状态：接收空
}

void UartDevice::b_transport(tlm::tlm_generic_payload& gp, sc_time& delay) {


    uint64_t addr   = gp.get_address();
    uint32_t* data  = reinterpret_cast<uint32_t*>(gp.get_data_ptr());

    // 输入校验：只接受 4 字节对齐的读写
    if (gp.get_data_length() != 4 || data == nullptr) {
        gp.set_response_status(tlm::TLM_BURST_ERROR_RESPONSE);
        return;
    }

    if (gp.get_command() == tlm::TLM_WRITE_COMMAND) {
        switch (addr) {
        case UARTDR_OFFSET: {
            m_dr = *data;
            char ch = static_cast<char>(*data & 0xFF);
            if (ch == '\n')
                fprintf(stderr, "[UART TX] \\n");
            else if (ch == ' ')
                fprintf(stderr, "[UART TX] <space>");
            else
                fprintf(stderr, "[UART TX] %c", ch);
            // 写入数据后清 TXFF（简化模型：FIFO 不满）
            m_fr &= ~TXFF_BIT;
            break;
        }
        case UARTCR_OFFSET:
            m_cr = *data;
            fprintf(stderr, "[UART] CR = 0x%llx\n", (unsigned long long)*data);
            break;
        default:
            fprintf(stderr, "[UART] Unknown write @ 0x%llx\n", (unsigned long long)addr);
            break;
        }
    } else if (gp.get_command() == tlm::TLM_READ_COMMAND) {
        switch (addr) {
        case UARTDR_OFFSET:
            *data = m_dr;
            break;
        case UARTFR_OFFSET:
            *data = m_fr;
            break;
        default:
            *data = 0;
            break;
        }
    }

    gp.set_response_status(tlm::TLM_OK_RESPONSE);
    delay += sc_time(10, SC_NS);  // 模拟访问延迟
}