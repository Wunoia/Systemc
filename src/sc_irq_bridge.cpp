// sc_irq_bridge.cpp
#include "sc_irq_bridge.h"
#include <cstdio>

static void report_irq(const char* name, int source, bool state,
                       const std::function<void(int, bool)>& cb)
{
    std::fprintf(stderr, "[Bridge] %s IRQ %s at %s (source=%d)\n",
                 name, state ? "raised" : "lowered",
                 sc_time_stamp().to_string().c_str(), source);
    std::fflush(stderr);   // 多线程下 stdio 有缓冲，不刷新会丢日志
    if (cb) cb(source, state);
    else    std::fprintf(stderr, "[Bridge] ERROR: qemu_irq_callback is NULL!\n");
}

void SCIrqBridge::on_timer_irq() {
    report_irq("Timer", 0, irq_in_timer.read(), qemu_irq_callback);
}

void SCIrqBridge::on_gpio_irq() {
    report_irq("GPIO",  1, irq_in_gpio.read(),  qemu_irq_callback);
}

void SCIrqBridge::on_spi_irq() {
    report_irq("SPI",   2, irq_in_spi.read(),   qemu_irq_callback);
}
