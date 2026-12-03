// timer_module.h — SystemC 定时器虚拟外设
// SP804 风格的简化寄存器模型，并非完整 SP804 实现
#ifndef TIMER_MODULE_H
#define TIMER_MODULE_H

#include <systemc.h>
#include <tlm.h>
#include <tlm_utils/simple_target_socket.h>
#include <iostream>

// 寄存器偏移
#define TIMER_LOAD_OFFSET    0x00
#define TIMER_VALUE_OFFSET   0x04
#define TIMER_CTRL_OFFSET     0x08
#define TIMER_IRQ_OFFSET      0x0C
#define TIMER_BGLOAD_OFFSET   0x10

// Control 位定义
#define CTRL_EN    (1 << 7)
#define CTRL_MODE  (1 << 6)  // 0=单次, 1=周期
#define CTRL_IE    (1 << 5)  // 中断使能

class TimerDevice : public sc_module {
public:
    tlm_utils::simple_target_socket<TimerDevice> socket;

    // 中断输出端口（连接到 Bridge）
    sc_out<bool> irq;

    SC_CTOR(TimerDevice) : socket("socket"), irq("irq") {
        socket.register_b_transport(this, &TimerDevice::b_transport);
        SC_THREAD(timer_thread);

        // IRQ 只由 irq_driver() 单一进程驱动，避免 b_transport 调用者
        // 与 timer_thread 被 SystemC 识别为多个 sc_signal writer
        SC_METHOD(irq_driver);
        sensitive << irq_update_event;
        dont_initialize();
    }

private:
    uint32_t m_load     = 0;
    uint32_t m_value    = 0;
    uint32_t m_control  = 0;
    uint32_t m_irq_stat = 0;
    uint32_t m_bgload   = 0;

    sc_event timer_start;       // 定时启动事件
    sc_event irq_update_event;  // IRQ 状态变化事件，由单一 driver 输出

    void b_transport(tlm::tlm_generic_payload& gp, sc_time& delay);
    void timer_thread();
    void irq_driver();
};

#endif