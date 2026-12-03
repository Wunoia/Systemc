// gpio_module.h — SystemC GPIO 虚拟外设
// ARM GPIO 风格的简化寄存器模型，并非完整 ARM GPIO 实现
#ifndef GPIO_MODULE_H
#define GPIO_MODULE_H

#include <systemc.h>
#include <tlm.h>
#include <tlm_utils/simple_target_socket.h>
#include <iostream>

#define GPIO_NUM_PINS 8

// 寄存器偏移（4 字节对齐）
#define GPIO_DATA_OFFSET  0x00
#define GPIO_DIR_OFFSET   0x04
#define GPIO_IS_OFFSET   0x08
#define GPIO_IBE_OFFSET  0x0C
#define GPIO_IEV_OFFSET  0x10
#define GPIO_IM_OFFSET   0x14
#define GPIO_RIS_OFFSET  0x18
#define GPIO_MIS_OFFSET  0x1C
#define GPIO_ICR_OFFSET  0x20

class GpioDevice : public sc_module {
public:
    tlm_utils::simple_target_socket<GpioDevice> socket;
    sc_out<bool> irq;

    SC_CTOR(GpioDevice) : socket("socket"), irq("irq") {
        socket.register_b_transport(this, &GpioDevice::b_transport);

        // IRQ 统一由单一进程驱动，避免不同调用上下文形成多 writer
        SC_METHOD(irq_driver);
        sensitive << irq_update_event;
        dont_initialize();
    }

    // 外部输入接口：模拟外部世界改变输入引脚
    // 只影响 DIR=0（输入）的引脚，触发边沿检测
    void set_input(uint8_t value) {
        uint8_t old_val = m_data;
        uint8_t input_mask = ~m_dir;
        m_data = (m_data & m_dir) | (value & input_mask);
        std::cout << "[GPIO] set_input: 0x" << std::hex << (int)value
                  << " → data=0x" << (int)m_data
                  << " (old=0x" << (int)old_val << ")" << std::endl;
        detect_edge(old_val, m_data);
    }

private:
    uint8_t m_data  = 0;
    uint8_t m_dir   = 0;
    uint8_t m_is    = 0;
    uint8_t m_ibe   = 0;
    uint8_t m_iev   = 0;
    uint8_t m_im    = 0;
    uint8_t m_ris   = 0;

    sc_event irq_update_event;  // IRQ 状态变化事件

    void b_transport(tlm::tlm_generic_payload& gp, sc_time& delay);
    void detect_edge(uint8_t old_val, uint8_t new_val);
    void check_and_raise_irq();
    void irq_driver();
};

#endif