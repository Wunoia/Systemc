// bridge_device.c — QEMU 自定义 MMIO 设备：整条桥的"总线侧端点"
#include "qemu/osdep.h"
#include "hw/sysbus.h"
#include "hw/misc/bridge_device.h"
#include "hw/irq.h"
#include "qom/object.h"
#include "qemu/timer.h"
#include "qemu/main-loop.h"

/* SystemC 侧用 extern "C" 导出的接口，链接时由 libscbridge.a 提供 */
extern void     sc_bridge_init(void);
extern uint32_t sc_bridge_read(uint64_t addr);
extern void     sc_bridge_write(uint64_t addr, uint32_t val);
extern void     sc_set_irq_callback(void (*cb)(int, bool));
extern void     sc_advance_time(uint64_t ns);
extern int      sc_bridge_check_irq(int* out_source, int* out_state);
extern void     sc_set_reset(int released);
extern uint32_t sc_get_spi_signals(void);
extern uint32_t sc_bridge_last_status(void);

/* 每 10 us 虚拟时间同步一次；测试另可用 TIME_ADV 寄存器精确推进 */
#define SYNC_INTERVAL_NS 10000

static BridgeDeviceState *bridge_state = NULL;

static void bridge_irq_handler(int source, bool state)
{
    if (bridge_state && source >= 0 && source < 3) {
        qemu_set_irq(bridge_state->irq[source], state ? 1 : 0);
    }
}

/* 定时器只做中断轮询，不推进时间。
 *
 * 为什么不用 QEMU_CLOCK_VIRTUAL 的差值来推进 SystemC 时间：
 * Windows 定时器精度约 1 ms，QEMU 启动后第一次回调的 delta 可达几十毫秒，
 * 一次 sc_advance_time() 会让 SystemC 跳过整帧 SPI 传输；guest 在两次 MMIO
 * 之间就错过了 CS/TXE/TC 等中间状态。实测该差值可达 32 ms。
 * 因此本设计从一开始就把"时间推进"做成 guest 显式可控的 TIME_ADV 寄存器，
 * 定时器只负责把 SystemC 产生的中断搬进 GIC。 */
static void bridge_sync_timer_cb(void *opaque)
{
    BridgeDeviceState *s = opaque;
    int64_t now = qemu_clock_get_ns(QEMU_CLOCK_VIRTUAL);

    int irq_source, irq_state;
    while (sc_bridge_check_irq(&irq_source, &irq_state)) {
        if (irq_source >= 0 && irq_source < 3) {
            qemu_set_irq(s->irq[irq_source], irq_state);
        }
    }

    timer_mod(s->sync_timer, now + SYNC_INTERVAL_NS);
}

static uint64_t bridge_read(void *opaque, hwaddr addr, unsigned size)
{
    /* 控制寄存器不走 TLM 路由，直接问 SystemC 顶层要信号电平 */
    if (addr == BRIDGE_REG_SPI_SIG)
        return sc_get_spi_signals();
    if (addr == BRIDGE_REG_STATUS)
        return sc_bridge_last_status();

    uint64_t v = sc_bridge_read(addr);
    return v;
}

static void bridge_write(void *opaque, hwaddr addr,
                         uint64_t val, unsigned size)
{
    BridgeDeviceState *s = opaque;

    /* 控制寄存器：显式时间推进 / 复位，保证测试确定性 */
    if (addr == BRIDGE_REG_TIME_ADV) {
        sc_advance_time((uint64_t)val);
        /* 推进期间外设可能拉高/拉低 irq，立刻搬进 GIC */
        int src, st;
        while (sc_bridge_check_irq(&src, &st)) {
            if (src >= 0 && src < 3) qemu_set_irq(s->irq[src], st);
        }
        return;
    }
    if (addr == BRIDGE_REG_RESET) {
        sc_set_reset((int)(val & 1u));
        return;
    }

    sc_bridge_write(addr, (uint32_t)val);

    /* 写完立刻取中断，避免 guest 已清中断而 GIC 仍认为 pending */
    int src, st;
    while (sc_bridge_check_irq(&src, &st)) {
        if (src >= 0 && src < 3) {
            qemu_set_irq(s->irq[src], st);
        }
    }
}

static const MemoryRegionOps bridge_ops = {
    .read = bridge_read,
    .write = bridge_write,
    .endianness = DEVICE_LITTLE_ENDIAN,
    .valid = {
        .min_access_size = 4,
        .max_access_size = 4,
    },
};

static void bridge_realize(DeviceState *dev, Error **errp)
{
    BridgeDeviceState *s  = BRIDGE_DEVICE(dev);
    SysBusDevice      *sbd = SYS_BUS_DEVICE(dev);

    memory_region_init_io(&s->mmio, OBJECT(s), &bridge_ops,
                          s, "bridge", 0x4000);
    sysbus_init_mmio(sbd, &s->mmio);

    bridge_state = s;

    sysbus_init_irq(sbd, &s->irq[0]);
    sysbus_init_irq(sbd, &s->irq[1]);
    sysbus_init_irq(sbd, &s->irq[2]);
    sc_set_irq_callback(bridge_irq_handler);

    s->sync_timer = timer_new_ns(QEMU_CLOCK_VIRTUAL, bridge_sync_timer_cb, s);
    timer_mod(s->sync_timer, SYNC_INTERVAL_NS);

    /* 启动 SystemC 独立线程；绝不能在这里直接 sc_start() */
    sc_bridge_init();
}

static void bridge_class_init(ObjectClass *oc, void *data)
{
    DeviceClass *dc = DEVICE_CLASS(oc);
    dc->realize = bridge_realize;
}

static const TypeInfo bridge_info = {
    .name          = TYPE_BRIDGE_DEVICE,
    .parent        = TYPE_SYS_BUS_DEVICE,
    .instance_size = sizeof(BridgeDeviceState),
    .class_init    = bridge_class_init,
};

static void bridge_register(void)
{
    type_register_static(&bridge_info);
}
type_init(bridge_register)
