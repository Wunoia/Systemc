# Systemc
Model Mounting Verification Based on SystemC

### spi测试用例
** 记得查看cmakelists.txt 文件，修改相关目录为自己电脑上的目录**
在MSYS2 UCRT64终端中依次运行：
```
cd 源码对应目录
// 此处为~/src/spi
mkdir build && cd build
cmake .. -G Ninja
ninja
./main.exe
```
即可运行测试用例main.cpp
正确输出如下：
```
        SystemC 3.0.2-Accellera --- Sep  1 2026 20:27:59
        Copyright (c) 1996-2025 by all Contributors,
        ALL RIGHTS RESERVED
start tester
number of tests:1
复位与读写测试
 复位期间 SR = 0x0000
 复位期间 irq/dam_req = 0
 复位后 SR = 0x0001;TX FIFO 为空
 BRR 读回一致
 WIDTH 读回一致
 IER 读回一致
 DMAER 读回一致
 CSCR 读回一致
 CR1 读回一致
number of tests:2
读写长度非4字节的数据测试
 测试: 读写操作不允许长度为非4字节的数据
number of tests:3
未知寄存器访问测试
 测试: 读写操作不允许访问未知的寄存器
number of tests:4
单帧回环,FIFO,CS状态测试
写入TXDR后TXE = 0;
CS = 0
传输完成
收到数据后 RXNE=1
回环接收数据 = 0x5A
RX 读空后 RXNE=0
start 清零后 CS 自动释放(高)
number of tests:5
cpol = 1,cpha = 1时传输测试
CS = 0
传输完成
CPOL=1,CPHA=1时 SCK = 1
回环接收数据 = 0xC3A5
start 清零后 CS 自动释放(高)
number of tests:6
TX FIFO 测试
4 帧写入后 TX FIFO 未满
4 帧传输完成
回环接收数据 = 0x11
回环接收数据 = 0x22
回环接收数据 = 0x33
回环接收数据 = 0x44
number of tests:7
RX FIFO 溢出测试
写满 8 帧后 TXFULL=1
8 帧收完后 RXFULL=1
// 注：此处为测试溢出状态，因此报错是正常的
Warning: spi_fifo_cs: RX FIFO overflow, frame dropped
In file: C:/msys64/home/Asus/Systemc-self/spi_fifo_cs.cpp:242
In process: tests.top.m_fifo_cs.fifo_proc @ 151586 ns
第 9 帧触发 OVR=1
溢出后回环接收数据 = 0x0
溢出后回环接收数据 = 0x1
溢出后回环接收数据 = 0x2
溢出后回环接收数据 = 0x3
溢出后回环接收数据 = 0x4
溢出后回环接收数据 = 0x5
溢出后回环接收数据 = 0x6
溢出后回环接收数据 = 0x7
RX 读空后 OVR 自动清除
number of tests:8
中断 IER(TC) 与 DMA 请求 DMAER(TXE)
TX FIFO 为空时产生 DMA 请求
关闭 DMAER 后请求撤销
TC 事件置位 irq
TC 状态位置位
清除事件后 irq 撤销
TC 用例接收数据正确
number of tests:9
片选控制 CSCR (CS_OFF / CS_POL)
CS_OFF=1 时传输中片选保持无效
CS_OFF 用例传输完成
CS_POL=1 时传输中片选为高
CS_POL 用例传输完成
CS_POL=1 时空闲片选为低
number of tests:a
4bit 位宽帧传输
4bit 用例传输完成
4bit 回环接收 = 0xB
```

### 桥的可行性验证

1. 进入本文件目录（**注意检查目录是否一致**）
需要在编译静态库后运行
然后运行如下代码
```
// 此处目录为~
g++ -std=c++17 -O2 -I/c/systemc/include \
    -I"$PWD/src" -I"$PWD/src/spi" -I"%PWD/src/spi/headfile" \
    -o test/bridge_alone_test.exe test/bridge_alone_test.cpp \
    "/c/msys64/home/Asus/joint_sim/systemc_uart/build/libscbridge.a" /c/systemc/lib/libsystemc.a -lkernel32 -lstdc++
./test/bridge_alone_test.exe
```

运行结果如下：
```
[standalone] init
[sc_bridge] worker thread started

Info: (I702) default timescale unit used for tracing: 1 ps (spi_l6_trace.vcd)
[sc_bridge] ready (worker thread)
[standalone] SR during reset              = 0x00000000
[standalone] SIG during reset             = 0x00000004
[standalone] SR after reset               = 0x00000001
[standalone] SR after TXDR                = 0x00000000
[standalone] SIG after TXDR               = 0x00000004
[standalone] SIG after start              = 0x00000000
[standalone] SR after 10us                = 0x00000007
[standalone] RXDR                         = 0x0000005A
[standalone] SIG after 10us               = 0x00000000
[standalone] done
```

### qemu挂载验证

1. 注意修改`build_lib.sh`和 run_spi_cosim.sh`中的路径

   - `build_lib.sh` 的 `DEPLOY=/c/msys64/home/Asus/joint_sim/systemc_uart/build/libscbridge.a`；
   - `run_spi_cosim.sh` 的 `QEMU="C:/msys64/home/Asus/qemu-build/build/qemu-system-arm.exe"` 和 `cd /c/msys64/home/Asus/qemu-build`

2. 修改qemu侧的`bridge_device{.c;.h}`,`meson.build`,`virt.c`文件
   
   - 将`bridge_device.h`移动到`~/include/hw/misc/`
   - 将`bridge_device.c`移动到`~/hw/misc/`
   - 确保` meson.build `的源文件列表里包含` bridge_device.c`
   - 修改`virt.c`文件
   先添加头文件
   ```
    #include "hw/misc/bridge_device.h"  // TYPE_BRIDGE_DEVICE
   ```
   然后在`create_gic(vms, sysmem);`之后加入
   ```
   // 课程指导书L4已添加的代码

   // 1. 创建 Bridge 设备
    DeviceState *bridge_dev = qdev_new(TYPE_BRIDGE_DEVICE);
    // 2. realize（实例化并注册设备）
    sysbus_realize_and_unref(SYS_BUS_DEVICE(bridge_dev), &error_fatal);
    // 3. 映射 MMIO（窗口 0x4000 字节，guest 侧 BRIDGE_BASE 必须一致）
    sysbus_mmio_map(SYS_BUS_DEVICE(bridge_dev), 0, 0x090C0000);

    // 4. Bridge 的 IRQ 输出 → GIC 的 IRQ 输入（Timer=10, GPIO=11, SPI=12）
    sysbus_connect_irq(SYS_BUS_DEVICE(bridge_dev), 0,
        qdev_get_gpio_in(vms->gic, BRIDGE_TIMER_SPI));
    sysbus_connect_irq(SYS_BUS_DEVICE(bridge_dev), 1,
        qdev_get_gpio_in(vms->gic, BRIDGE_GPIO_SPI));

    // 额外添加spi即可
    sysbus_connect_irq(SYS_BUS_DEVICE(bridge_dev), 2,
        qdev_get_gpio_in(vms->gic, BRIDGE_SPI_SPI));
   ```

3. 编译静态库

   - 注意`build_lib.sh`里的 `DEPLOY`路径，创建对应的存放libscbridge.a的build文件夹
   eg：我的路径为`/c/msys64/home/Asus/joint_sim/systemc_uart/build/libscbridge.a`，则在systemc_uart目录下创建build文件夹
   - 然后进入build_lib.sh所在目录，运行`bash ./build_lib.sh`
成功后终端最后一行输出如下：
`done: /c/msys64/home/Asus/joint_sim/systemc_uart/build/libscbridge.a`

        **注意**：不要把`main.cpp`编译进静态库，会导致`undefined reference to sc_main`

4. 编译guest程序
    - 进入build_guest.sh所在目录，运行`bash ./build_guest.sh`
    产物是对应目录下的`spi_guest.elf`
    - `run_spi_cosim.sh`会调用`tools/extract_guest.py`把逐字符日志还原成可读文本
    - 运行`./run_spi_cosim.sh`
    产物：`logs/spi_cosim.log`日志，`spi_l6_trace.vcd`波形文件

等待一分钟左右则会有输出如下：
```
[cosim] building SystemC library and guest...
[cosim] relinking QEMU (only changed objects)
[cosim] running QEMU + SystemC
[cosim] -------- guest result --------
========================================
[GUEST] SPI <-> QEMU <-> SystemC cosim
========================================
[GUEST] T1: reset and register access
  SR during reset = 0x00000000
  PASS: SR = 0 during reset
  PASS: irq/dma = 0 during reset
  PASS: TX FIFO empty after reset
  PASS: BRR readback
  PASS: WIDTH readback
  PASS: IER readback
  PASS: DMAER readback
  PASS: CSCR readback
  PASS: CR1 readback
[GUEST] T2: TLM response status is visible
  last TLM status = 0x00000002
  PASS: unknown register -> ADDRESS_ERROR
  PASS: valid register -> OK
[GUEST] T3: single frame loopback, FIFO and CS
  PASS: TXE = 0 after TXDR write
  PASS: CS asserted (low) during transfer
  PASS: transfer complete
  PASS: RXNE = 1 after reception
  loopback = 0x0000005A
  PASS: loopback data = 0x5A
  PASS: RXNE = 0 after RX read
  PASS: CS released after start cleared
[GUEST] T4: CPOL=1 CPHA=1, 16-bit frame
  PASS: CS asserted in mode 11
  PASS: mode 11 transfer complete
  PASS: SCK idle high with CPOL=1
  loopback = 0x0000C3A5
  PASS: loopback data = 0xC3A5
  PASS: CS released in mode 11
[GUEST] T5: TX FIFO (4 frames)
  PASS: TX FIFO not full after 4 frames
  TC events = 0x00000004
  PASS: 4 frames transferred
  PASS: TX FIFO loopback frame
  PASS: TX FIFO loopback frame
  PASS: TX FIFO loopback frame
  PASS: TX FIFO loopback frame
[GUEST] T6: RX FIFO overflow
  PASS: TXFULL after 8 writes
  PASS: RXFULL after 8 frames
  PASS: OVR after 9th frame
  PASS: RX FIFO contents preserved
  PASS: RX FIFO contents preserved
  PASS: RX FIFO contents preserved
  PASS: RX FIFO contents preserved
  PASS: RX FIFO contents preserved
  PASS: RX FIFO contents preserved
  PASS: RX FIFO contents preserved
  PASS: RX FIFO contents preserved
  PASS: OVR cleared after RX drained
[GUEST] T7: IER(TC) interrupt and DMAER(TXE) request
  PASS: DMA request when TX FIFO empty
  PASS: DMA request withdrawn
  PASS: TC event asserts irq
  PASS: TC status bit set
  PASS: irq withdrawn after SR read
  PASS: TC case loopback data
[GUEST] T8: CSCR (CS_OFF / CS_POL)
  PASS: CS inactive with CS_OFF
  PASS: CS_OFF transfer complete
  PASS: CS high with CS_POL=1
  PASS: CS_POL transfer complete
  PASS: CS idle low with CS_POL=1
[GUEST] T9: 4-bit frame transfer
  PASS: 4-bit transfer complete
  loopback = 0x0000000B
  PASS: 4-bit loopback = 0xB
[GUEST] RESULT: ALL TESTS PASSED

[cosim] --------------------------------
[cosim] full log: /home/Asus/systemc/logs/spi_cosim.log
[cosim] guest text: /home/Asus/systemc/logs/guest_output.log
[cosim] RESULT: PASSED
```
