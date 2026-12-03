// sc_bridge_c.cpp — L6 独立线程架构 + 完整时间同步 + SPI 设备接入
//
// 设计要点（一开始就要全部想清楚，事后补会推翻整条链路）：
//  1. QEMU 是 C，SystemC 是 C++：中间只能有一层 extern "C" 薄壳。
//  2. QEMU 的 MMIO 回调是"同步函数调用"，SystemC 的 wait() 需要 sc_start()
//     持续调度；两者不能在同一线程里各跑各的事件循环（Windows 上 QEMU 用
//     Fiber 做协程，栈很小，直接 sc_start() 会崩）。所以 SystemC 跑独立线程。
//  3. 两个线程的交互用"请求队列 + 条件变量"：QEMU 线程投一个请求、阻塞等待，
//     SystemC 线程取请求、执行 TLM 事务 / 推进时间、通知完成。任何时刻
//     只有 SystemC 线程碰 SystemC 对象，天然避免竞态。
//  4. 时间同步从一开始就设计成三层：每次 MMIO 后至少推进 1 ns 让信号链
//     稳定；guest 通过 TIME_ADV 控制寄存器显式推进指定纳秒（权威时间源）；
//     QEMU 定时器只轮询中断、不推进时间（Windows 定时器精度太粗）。
//     这样"等待一帧传输"是确定的，不随主机负载漂移。

#include "bridge_multi.h"
#include "uart_module.h"
#include "timer_module.h"
#include "gpio_module.h"
#include "sc_irq_bridge.h"
#include "spi_controller_top.h"

#include <systemc.h>
#include <tlm.h>
#include <windows.h>
#include <mutex>
#include <condition_variable>
#include <atomic>
#include <cstring>
#include <cstdio>

/* ---------------- SystemC 对象（只在 worker 线程里创建/访问） ---------------- */
static SCBridgeMulti*      g_bridge     = nullptr;
static UartDevice*         g_uart       = nullptr;
static TimerDevice*        g_timer      = nullptr;
static GpioDevice*         g_gpio       = nullptr;
static SCIrqBridge*        g_irq_bridge = nullptr;
static spi_controller_top* g_spi        = nullptr;
static sc_trace_file*      g_tf         = nullptr;

static sc_signal<bool>*         timer_irq_sig = nullptr;
static sc_signal<bool>*         gpio_irq_sig  = nullptr;
static sc_signal<bool>*         spi_irq_sig   = nullptr;
static sc_signal<bool>*         spi_rst_n     = nullptr;
static sc_signal<bool>*         spi_sck       = nullptr;
static sc_signal<bool>*         spi_data      = nullptr;   // MOSI <-> MISO 环回
static sc_signal<bool>*         spi_cs_n      = nullptr;
static sc_signal<bool>*         spi_dma_req   = nullptr;
static sc_signal<sc_uint<32> >* spi_clk_freq  = nullptr;

/* ---------------- 线程间请求队列 ---------------- */
static HANDLE                   g_sc_thread = NULL;
static std::mutex               g_mutex;
static std::condition_variable  g_cv_request;
static std::condition_variable  g_cv_done;
static std::atomic<bool>        g_sc_ready(false);
static std::atomic<bool>        g_sc_stop(false);

enum ReqType {
    REQ_NONE = 0,
    REQ_READ,
    REQ_WRITE,
    REQ_ADVANCE_TIME,
    REQ_SET_RESET,
    REQ_GET_SIGNALS
};
static ReqType  g_req_type   = REQ_NONE;
static uint64_t g_req_addr   = 0;
static uint32_t g_req_data   = 0;
static uint32_t g_req_result = 0;
static uint64_t g_req_ns     = 0;

/* 中断事件用一个原子槽位暂存，QEMU 侧轮询取走 */
static std::atomic<int>  g_pending_irq_source(-1);
static std::atomic<bool> g_pending_irq_state(false);

/* TLM 响应状态：worker 线程写，QEMU 线程读，所以用 atomic */
static std::atomic<uint32_t> g_last_status(0);

static uint32_t encode_tlm_status(tlm::tlm_response_status s)
{
    switch (s) {
    case tlm::TLM_OK_RESPONSE:             return 0;
    case tlm::TLM_GENERIC_ERROR_RESPONSE:  return 1;
    case tlm::TLM_ADDRESS_ERROR_RESPONSE:  return 2;
    default:                               return 3;
    }
}

/*
 * 每次事务后必须推进"非零"的仿真时间。
 * 原因：b_transport 里对 sc_signal 的写入要经历
 *   更新相 → 值变事件 → 敏感的 SC_METHOD/SC_THREAD 再执行 → 再写下一级信号
 * 的多级 delta 链。sc_start(SC_ZERO_TIME) 在这种跨线程调用下常常只跑一层，
 * 导致"写了一个寄存器，下一次读还是旧值"（滞后一个事务）。
 * 推进 1 ns 与基线 testbench 里的 wait(1, SC_NS) 等价，且远小于 SPI 位周期。
 */
static void sc_settle(const sc_time& delay)
{
    sc_start(delay > SC_ZERO_TIME ? delay : sc_time(1, SC_NS));
}

static void sc_irq_callback(int source, bool state)
{
    g_pending_irq_source.store(source);
    g_pending_irq_state.store(state);
}

/* 复位信号必须由一个真正的 SystemC 进程来驱动。
 * 直接在工作线程里 sc_signal::write() 不会进入 SystemC 的更新队列，
 * 会出现"写了但外设没看见"的假复位。 */
SC_MODULE(SpiResetDriver)
{
    sc_out<bool> rst_n;
    sc_event     trigger;
    bool         value;

    SC_CTOR(SpiResetDriver) : value(true)
    {
        SC_METHOD(drive);
        sensitive << trigger;
        dont_initialize();
    }

    void drive() { rst_n.write(value); }
};

static SpiResetDriver* g_reset_drv = nullptr;

static DWORD WINAPI sc_sim_thread_func(LPVOID)
{
    std::fprintf(stderr, "[sc_bridge] worker thread started\n");

    /* --- 1. 实例化所有 SystemC 模块 --- */
    g_bridge     = new SCBridgeMulti("bridge");
    g_uart       = new UartDevice("uart");
    g_timer      = new TimerDevice("timer");
    g_gpio       = new GpioDevice("gpio");
    g_irq_bridge = new SCIrqBridge("irq_bridge");
    g_spi        = new spi_controller_top("spi");

    g_bridge->uart_socket.bind(g_uart->socket);
    g_bridge->timer_socket.bind(g_timer->socket);
    g_bridge->gpio_socket.bind(g_gpio->socket);
    g_bridge->spi_socket.bind(g_spi->tgt_socket);

    /* --- 2. 老外设的中断连线（沿用 L4/L5） --- */
    timer_irq_sig = new sc_signal<bool>("timer_irq_sig");
    gpio_irq_sig  = new sc_signal<bool>("gpio_irq_sig");
    g_timer->irq(*timer_irq_sig);
    g_irq_bridge->irq_in_timer(*timer_irq_sig);
    g_gpio->irq(*gpio_irq_sig);
    g_irq_bridge->irq_in_gpio(*gpio_irq_sig);

    /* --- 3. SPI DUT 的信号绑定 ---
     * DUT 不是"纯寄存器模型"，它有 rst_n / clk_sys_freq / SPI 引脚 / irq /
     * dma_req 这些普通 sc_port。TLM socket 只负责寄存器读写，这些引脚必须
     * 在顶层接上真实信号，否则 SystemC 会在 elaborate 阶段报 E109 port not bound。
     * mosi 与 miso 接同一根信号 = 环回，从机发回的就是主机发出的位。 */
    spi_irq_sig  = new sc_signal<bool>("spi_irq_sig");
    spi_rst_n    = new sc_signal<bool>("spi_rst_n");
    spi_sck      = new sc_signal<bool>("spi_sck");
    spi_data     = new sc_signal<bool>("spi_data");
    spi_cs_n     = new sc_signal<bool>("spi_cs_n");
    spi_dma_req  = new sc_signal<bool>("spi_dma_req");
    spi_clk_freq = new sc_signal<sc_uint<32> >("spi_clk_freq");

    g_spi->rst_n(*spi_rst_n);
    g_spi->clk_sys_freq(*spi_clk_freq);
    g_spi->sck(*spi_sck);
    g_spi->mosi(*spi_data);
    g_spi->miso(*spi_data);
    g_spi->cs_n(*spi_cs_n);
    g_spi->irq(*spi_irq_sig);
    g_spi->dma_req(*spi_dma_req);
    g_irq_bridge->irq_in_spi(*spi_irq_sig);
    g_irq_bridge->qemu_irq_callback = sc_irq_callback;

    /* 复位由专用 SystemC 进程驱动；先排一次事件，让初始电平 = 释放复位 */
    g_reset_drv = new SpiResetDriver("spi_reset_drv");
    g_reset_drv->rst_n(*spi_rst_n);
    g_reset_drv->value = true;
    g_reset_drv->trigger.notify(SC_ZERO_TIME);

    spi_clk_freq->write(100000000u);   // 100 MHz 系统时钟（常量，不在仿真中改）

    /* --- 4. 波形：CS/SCK/IRQ 这类非寄存器信号靠 VCD 观测 --- */
    g_tf = sc_create_vcd_trace_file("spi_l6_trace");
    sc_trace(g_tf, *spi_irq_sig, "spi_irq");
    sc_trace(g_tf, *spi_cs_n,    "spi_cs_n");
    sc_trace(g_tf, *spi_sck,     "spi_sck");
    sc_trace(g_tf, *spi_dma_req, "spi_dma_req");

    /* --- 5. 初始化：推进 1 ns，让复位驱动器输出初始高电平并完成 elaboration --- */
    sc_start(sc_time(1, SC_NS));
    g_sc_ready = true;
    std::fprintf(stderr, "[sc_bridge] ready (worker thread)\n");

    /* --- 6. 请求循环 --- */
    while (!g_sc_stop.load()) {
        std::unique_lock<std::mutex> lock(g_mutex);
        g_cv_request.wait(lock, [] {
            return g_req_type != REQ_NONE || g_sc_stop.load();
        });
        if (g_sc_stop.load()) break;

        ReqType req = g_req_type;
        g_req_type = REQ_NONE;
        lock.unlock();

        switch (req) {
        case REQ_READ: {
            tlm::tlm_generic_payload gp;
            sc_time delay = SC_ZERO_TIME;
            uint8_t data[4] = {0, 0, 0, 0};
            gp.set_command(tlm::TLM_READ_COMMAND);
            gp.set_address(g_req_addr);
            gp.set_data_ptr(data);
            gp.set_data_length(4);
            gp.set_streaming_width(4);
            gp.set_byte_enable_ptr(nullptr);
            gp.set_byte_enable_length(0);
            gp.set_dmi_allowed(false);
            gp.set_response_status(tlm::TLM_INCOMPLETE_RESPONSE);

            g_bridge->b_transport(gp, delay);
            g_last_status.store(encode_tlm_status(gp.get_response_status()));
            std::memcpy(&g_req_result, data, 4);   // 主机是小端，与 QEMU 一致

            /* 读 SR 会触发 DUT 内部的清事件脉冲，必须让多级 delta 链跑完 */
            sc_settle(delay);
            break;
        }
        case REQ_WRITE: {
            tlm::tlm_generic_payload gp;
            sc_time delay = SC_ZERO_TIME;
            uint8_t data[4];
            std::memcpy(data, &g_req_data, 4);
            gp.set_command(tlm::TLM_WRITE_COMMAND);
            gp.set_address(g_req_addr);
            gp.set_data_ptr(data);
            gp.set_data_length(4);
            gp.set_streaming_width(4);
            gp.set_byte_enable_ptr(nullptr);
            gp.set_byte_enable_length(0);
            gp.set_dmi_allowed(false);
            gp.set_response_status(tlm::TLM_INCOMPLETE_RESPONSE);

            g_bridge->b_transport(gp, delay);
            g_last_status.store(encode_tlm_status(gp.get_response_status()));
            sc_settle(delay);
            break;
        }
        case REQ_ADVANCE_TIME: {
            /* 关键：只有 sc_start(一段时间) 才会让 SPI 的 SCK 边沿、
             * FIFO 状态机、帧完成脉冲真正发生。 */
            sc_time delta(static_cast<double>(g_req_ns), SC_NS);
            sc_start(delta);
            break;
        }
        case REQ_SET_RESET: {
            g_reset_drv->value = (g_req_data != 0u);
            g_reset_drv->trigger.notify(SC_ZERO_TIME);
            sc_start(sc_time(1, SC_NS));
            break;
        }
        case REQ_GET_SIGNALS: {
            uint32_t f = 0;
            if (spi_irq_sig->read())  f |= (1u << 0);
            if (spi_dma_req->read())  f |= (1u << 1);
            if (spi_cs_n->read())     f |= (1u << 2);
            if (spi_sck->read())      f |= (1u << 3);
            g_req_result = f;
            sc_start(sc_time(1, SC_NS));
            break;
        }
        default:
            break;
        }

        g_cv_done.notify_one();
    }

    sc_close_vcd_trace_file(g_tf);
    delete g_reset_drv;
    delete g_spi;
    delete g_irq_bridge;
    delete g_gpio;
    delete g_timer;
    delete g_uart;
    delete g_bridge;
    return 0;
}

/* ---------------- extern "C"：QEMU 能调用的全部入口 ---------------- */
extern "C" {

void sc_bridge_init(void)
{
    static bool inited = false;
    if (inited) return;
    inited = true;

    g_sc_stop  = false;
    g_sc_ready = false;
    g_sc_thread = CreateThread(NULL, 16 * 1024 * 1024,
                               sc_sim_thread_func, NULL, 0, NULL);
    while (!g_sc_ready.load()) Sleep(10);   // 等 SystemC 完成 elaboration
}

uint32_t sc_bridge_read(uint64_t addr)
{
    std::unique_lock<std::mutex> lock(g_mutex);
    g_req_addr = addr;
    g_req_type = REQ_READ;
    g_cv_request.notify_one();
    g_cv_done.wait(lock);
    return g_req_result;
}

void sc_bridge_write(uint64_t addr, uint32_t data)
{
    std::unique_lock<std::mutex> lock(g_mutex);
    g_req_addr = addr;
    g_req_data = data;
    g_req_type = REQ_WRITE;
    g_cv_request.notify_one();
    g_cv_done.wait(lock);
}

void sc_advance_time(uint64_t ns)
{
    std::unique_lock<std::mutex> lock(g_mutex);
    g_req_ns = ns;
    g_req_type = REQ_ADVANCE_TIME;
    g_cv_request.notify_one();
    g_cv_done.wait(lock);
}

void sc_set_reset(int released)
{
    std::unique_lock<std::mutex> lock(g_mutex);
    g_req_data = released ? 1u : 0u;
    g_req_type = REQ_SET_RESET;
    g_cv_request.notify_one();
    g_cv_done.wait(lock);
}

uint32_t sc_get_spi_signals(void)
{
    std::unique_lock<std::mutex> lock(g_mutex);
    g_req_type = REQ_GET_SIGNALS;
    g_cv_request.notify_one();
    g_cv_done.wait(lock);
    return g_req_result;
}

uint32_t sc_bridge_last_status(void)
{
    return g_last_status.load();
}

int sc_bridge_check_irq(int* out_source, int* out_state)
{
    int src = g_pending_irq_source.load();
    if (src < 0) return 0;
    *out_source = src;
    *out_state  = g_pending_irq_state.load() ? 1 : 0;
    g_pending_irq_source.store(-1);
    return 1;
}

void sc_set_irq_callback(void (*cb)(int, bool))
{
    (void)cb;   /* 中断走原子槽位轮询，这里保留接口兼容旧代码 */
}

} // extern "C"
