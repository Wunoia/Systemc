// gpio_module.cpp
#include "gpio_module.h"

void GpioDevice::b_transport(tlm::tlm_generic_payload& gp, sc_time& delay) {
    uint64_t addr = gp.get_address();
    uint32_t* data = reinterpret_cast<uint32_t*>(gp.get_data_ptr());

    if (gp.get_data_length() != 4 || data == nullptr) {
        gp.set_response_status(tlm::TLM_BURST_ERROR_RESPONSE);
        return;
    }

    if (gp.get_command() == tlm::TLM_WRITE_COMMAND) {
        switch (addr) {
        case GPIO_DATA_OFFSET: {
            uint8_t old_val = m_data;
            uint8_t wr_mask = (*data) & m_dir;
            m_data = (m_data & ~m_dir) | wr_mask;
            std::cout << "[GPIO] DATA write: 0x" << std::hex << (int)m_data
                      << " (old=0x" << (int)old_val << ")" << std::endl;
            detect_edge(old_val, m_data);
            break;
        }
        case GPIO_DIR_OFFSET:
            m_dir = (uint8_t)(*data);
            std::cout << "[GPIO] DIR = 0x" << std::hex << (int)m_dir << std::endl;
            break;
        case GPIO_IS_OFFSET:
            m_is = (uint8_t)(*data);
            break;
        case GPIO_IBE_OFFSET:
            m_ibe = (uint8_t)(*data);
            break;
        case GPIO_IEV_OFFSET:
            m_iev = (uint8_t)(*data);
            break;
        case GPIO_IM_OFFSET:
            m_im = (uint8_t)(*data);
            check_and_raise_irq();
            break;
        case GPIO_ICR_OFFSET:
            m_ris &= ~(uint8_t)(*data);
            check_and_raise_irq();
            break;
        default:
            break;
        }
    } else if (gp.get_command() == tlm::TLM_READ_COMMAND) {
        switch (addr) {
        case GPIO_DATA_OFFSET:
            *data = m_data;
            break;
        case GPIO_DIR_OFFSET:
            *data = m_dir;
            break;
        case GPIO_RIS_OFFSET:
            *data = m_ris;
            break;
        case GPIO_MIS_OFFSET:
            *data = m_ris & m_im;
            break;
        default:
            *data = 0;
            break;
        }
    }

    gp.set_response_status(tlm::TLM_OK_RESPONSE);
    delay += sc_time(5, SC_NS);
}

void GpioDevice::detect_edge(uint8_t old_val, uint8_t new_val) {
    uint8_t changed = old_val ^ new_val;
    changed &= ~m_dir;  // 仅检测输入引脚的边沿，输出写不触发中断

    for (int i = 0; i < GPIO_NUM_PINS; i++) {
        uint8_t pin_bit = (1 << i);
        if (!(changed & pin_bit)) continue;

        bool old_pin = (old_val >> i) & 1;
        bool new_pin = (new_val >> i) & 1;

        if (m_is & pin_bit) {
            bool level = new_pin;
            if ((level && (m_iev & pin_bit)) || (!level && !(m_iev & pin_bit))) {
                m_ris |= pin_bit;
            }
        } else {
            if (m_ibe & pin_bit) {
                m_ris |= pin_bit;
                std::cout << "[GPIO] Pin " << i << " double-edge triggered" << std::endl;
            } else {
                bool rising  = !old_pin && new_pin;
                bool falling = old_pin && !new_pin;

                if ((rising && (m_iev & pin_bit)) || (falling && !(m_iev & pin_bit))) {
                    m_ris |= pin_bit;
                    std::cout << "[GPIO] Pin " << i << " edge triggered ("
                              << (rising ? "rising" : "falling") << ")" << std::endl;
                }
            }
        }
    }

    check_and_raise_irq();
}

void GpioDevice::check_and_raise_irq() {
    // 不在当前调用进程中直接写 irq，只请求单一 driver 更新输出
    irq_update_event.notify(SC_ZERO_TIME);
}

void GpioDevice::irq_driver() {
    uint8_t mis = m_ris & m_im;
    bool should_assert = (mis != 0);

    if (should_assert != irq.read()) {
        irq.write(should_assert);
        if (should_assert) {
            std::cout << "[GPIO] IRQ raised, MIS=0x" << std::hex
                      << (int)mis << std::endl;
        } else {
            std::cout << "[GPIO] IRQ lowered" << std::endl;
        }
    }
}