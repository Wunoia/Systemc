// sc_irq_bridge.h — 把 SystemC 的电平信号翻译成"发给 QEMU 的中断事件"
#ifndef SC_IRQ_BRIDGE_H
#define SC_IRQ_BRIDGE_H

#include <systemc.h>
#include <functional>

/*
 * 外设输出的 irq 是一根 sc_signal<bool>（电平）。
 * QEMU 的中断控制器需要的是"这一刻把这根线拉高/拉低"的事件。
 * 本模块用 SC_METHOD + sensitive 做电平→事件转换，source 编号对应
 * QEMU bridge-device 的 irq[] 下标：0=Timer, 1=GPIO, 2=SPI。
 */
class SCIrqBridge : public sc_module
{
public:
    sc_in<bool> irq_in_timer;
    sc_in<bool> irq_in_gpio;
    sc_in<bool> irq_in_spi;

    std::function<void(int, bool)> qemu_irq_callback;

    SC_CTOR(SCIrqBridge)
        : irq_in_timer("irq_in_timer"),
          irq_in_gpio("irq_in_gpio"),
          irq_in_spi("irq_in_spi")
    {
        SC_METHOD(on_timer_irq);
        sensitive << irq_in_timer;
        dont_initialize();

        SC_METHOD(on_gpio_irq);
        sensitive << irq_in_gpio;
        dont_initialize();

        SC_METHOD(on_spi_irq);
        sensitive << irq_in_spi;
        dont_initialize();
    }

private:
    void on_timer_irq();
    void on_gpio_irq();
    void on_spi_irq();
};

#endif
