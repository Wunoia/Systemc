// timer_module.cpp
#include "timer_module.h"

void TimerDevice::b_transport(tlm::tlm_generic_payload& gp, sc_time& delay) {
    uint64_t addr = gp.get_address();
    uint32_t* data = reinterpret_cast<uint32_t*>(gp.get_data_ptr());

    if (gp.get_data_length() != 4 || data == nullptr) {
        gp.set_response_status(tlm::TLM_BURST_ERROR_RESPONSE);
        return;
    }

    if (gp.get_command() == tlm::TLM_WRITE_COMMAND) {
        switch (addr) {
        case TIMER_LOAD_OFFSET:
            m_load = *data;
            m_bgload = *data;
            m_value = *data;
            fprintf(stderr, "[Timer] Load = %u\n", *data);
            break;
        case TIMER_CTRL_OFFSET:
            m_control = *data;
            fprintf(stderr, "[Timer] Control = 0x%x\n", *data);
            if (*data & CTRL_EN) {
                timer_start.notify();
            }
            break;
        case TIMER_IRQ_OFFSET:
            if (*data & 0x1) {
                m_irq_stat &= ~0x1;
                irq_update_event.notify(SC_ZERO_TIME);
                fprintf(stderr, "[Timer] IRQ cleared\n");
            }
            break;
        case TIMER_BGLOAD_OFFSET:
            m_bgload = *data;
            fprintf(stderr, "[Timer] BGLoad = %u\n", *data);
            break;
        default:
            fprintf(stderr, "[Timer] Unknown offset: 0x%x\n", addr);
            break;
        }
    } else if (gp.get_command() == tlm::TLM_READ_COMMAND) {
        switch (addr) {
        case TIMER_VALUE_OFFSET:
            *data = m_value;
            break;
        case TIMER_CTRL_OFFSET:
            *data = m_control;
            break;
        case TIMER_IRQ_OFFSET:
            *data = m_irq_stat;
            break;
        default:
            *data = 0;
            break;
        }
    }

    gp.set_response_status(tlm::TLM_OK_RESPONSE);
    delay += sc_time(10, SC_NS);
}

void TimerDevice::timer_thread() {
    while (true) {
        if (!(m_control & CTRL_EN)) wait(timer_start);

        if (!(m_control & CTRL_EN)) continue;

        fprintf(stderr, "[Timer] Thread started, load = %u\n", m_load);

        while (m_control & CTRL_EN) {
            // 每次 wait 前检查，防止 Load=0 或 BGLoad=0 导致零时间循环
            if (m_load == 0) {
                std::cerr << "[Timer] Error: Load must be > 0" << std::endl;
                m_control &= ~CTRL_EN;
                break;
            }

            // 简化模型：等待 load 个 SC_NS 模拟倒计时
            // 注意：等待期间 m_value 不逐周期递减，仅在超时时置 0
            wait(m_load, SC_NS);

            // 等待期间可能被 Guest 关闭 EN，醒来后立即检查
            if (!(m_control & CTRL_EN))
                break;

            m_value = 0;

            if (m_control & CTRL_IE) {
                m_irq_stat |= 0x1;
                irq_update_event.notify(SC_ZERO_TIME);
                std::cout << "[Timer] IRQ raised at " << sc_time_stamp() << std::endl;
            }

            if (m_control & CTRL_MODE) {
                m_value = m_bgload;
                m_load = m_bgload;
            } else {
                m_control &= ~CTRL_EN;
                break;
            }
        }
    }
}

void TimerDevice::irq_driver() {
    // 只有本进程写 irq，避免 sc_signal 多 writer (E115)
    irq.write((m_irq_stat & 0x1) != 0);
}