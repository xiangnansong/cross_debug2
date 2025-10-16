# A55-A520 双核共享内存通信方案

## 系统架构

```
┌─────────────────────────────────────────────────────────┐
│                    共享内存区域                          │
│                  (0x80000000, 1MB)                      │
├─────────────────────────────────────────────────────────┤
│  参数区 (4KB)                                           │
│  - magic, version                                       │
│  - param1, param2, param3, param4                      │
│  - update_flag                                          │
├─────────────────────────────────────────────────────────┤
│  日志区 (512KB)                                         │
│  - log_header (写入/读取偏移)                           │
│  - 环形缓冲区                                           │
└─────────────────────────────────────────────────────────┘
         ↑                                    ↑
         │                                    │
    ┌────┴─────┐                        ┌────┴─────┐
    │   A520   │                        │   A55    │
    │  Linux   │                        │ 裸机程序  │
    │          │                        │          │
    │ sysfs    │ ←── 参数配置 ───       │          │
    │ /sys/    │                        │          │
    │ kernel/  │                        │ a55_     │
    │ a55_     │                        │ printf() │
    │ params/  │                        │          │
    │          │ ──→ 打印日志 ──→       │          │
    └──────────┘                        └──────────┘
```

## 文件说明

### 1. `shared_mem.h`
共享内存结构定义，包含：
- 内存布局定义
- 参数结构体
- 日志缓冲区结构
- 内存屏障宏

### 2. `a520_sharedmem.c`
A520 Linux内核驱动模块，功能：
- 创建sysfs接口用于参数配置
- 初始化共享内存
- 读取A55日志并打印到内核日志

### 3. `a55_main.c`
A55裸机程序，功能：
- 读取共享内存参数
- 实现`a55_printf()`通过共享内存发送日志
- 主应用逻辑

### 4. `a55_startup.S`
A55启动汇编代码

### 5. `a55_linker.ld`
A55链接脚本

## 编译步骤

### 前提条件
```bash
# 需要安装的工具
# 1. Linux内核头文件
sudo apt-get install linux-headers-$(uname -r)

# 2. ARM64交叉编译工具链
sudo apt-get install gcc-aarch64-linux-gnu
# 或下载裸机工具链
# https://developer.arm.com/downloads/-/arm-gnu-toolchain-downloads
```

### 编译A520内核模块
```bash
# 设置内核源码路径（如果不是当前运行的内核）
export KERNEL_DIR=/path/to/your/kernel/source

# 编译模块
make module

# 输出文件：a520_sharedmem.ko
```

### 编译A55裸机程序
```bash
# 设置交叉编译工具链（根据实际工具链修改）
export CROSS_COMPILE=aarch64-none-elf-

# 编译裸机程序
make baremetal

# 输出文件：
# - a55_program.elf (ELF格式)
# - a55_program.bin (二进制格式)
# - a55_program.dis (反汇编文件，用于调试)
```

### 一次性编译全部
```bash
make all
```

## 部署和使用

### 1. 配置设备树（Device Tree）

在设备树中预留共享内存区域：

```dts
/ {
    reserved-memory {
        #address-cells = <2>;
        #size-cells = <2>;
        ranges;

        a55_shared_mem: a55_shared@80000000 {
            compatible = "shared-dma-pool";
            reg = <0x0 0x80000000 0x0 0x00100000>; /* 1MB */
            no-map;
        };
    };
};
```

### 2. 加载A520内核模块

```bash
# 在A520上加载模块
sudo insmod a520_sharedmem.ko

# 验证模块加载
lsmod | grep a520_sharedmem
dmesg | tail -20

# 应该看到类似输出：
# sharedmem: module loaded, sysfs at /sys/kernel/a55_params/
```

### 3. 启动A55裸机程序

具体方法取决于你的SoC启动机制：

```bash
# 方法1: 通过remoteproc框架
echo a55_program.elf > /sys/class/remoteproc/remoteprocX/firmware
echo start > /sys/class/remoteproc/remoteprocX/state

# 方法2: 直接加载到内存并启动（需要硬件支持）
# 这通常在U-Boot或其他bootloader中完成
```

### 4. 配置参数（通过sysfs）

```bash
# 查看当前参数
cat /sys/kernel/a55_params/param1
cat /sys/kernel/a55_params/status

# 设置参数
echo 100 > /sys/kernel/a55_params/param1
echo 200 > /sys/kernel/a55_params/param2
echo 300 > /sys/kernel/a55_params/param3
echo 400 > /sys/kernel/a55_params/param4

# 参数会自动通过共享内存传递给A55
```

### 5. 查看A55日志

```bash
# A55的打印会自动出现在内核日志中
dmesg -w

# 应该看到类似输出：
# A55: [A55] Bare-metal program started
# A55: [A55] Shared memory base: 0x80000000
# A55: [A55] Running... counter=0
# A55: [A55] Parameters updated:
# A55:   param1 = 100
# A55:   param2 = 200
```

## 测试脚本

```bash
#!/bin/bash
# test_communication.sh

echo "=== A55-A520 Communication Test ==="

# 1. 检查模块是否加载
if ! lsmod | grep -q a520_sharedmem; then
    echo "Error: Module not loaded"
    exit 1
fi

# 2. 显示当前状态
echo "Current status:"
cat /sys/kernel/a55_params/status

# 3. 测试参数设置
echo ""
echo "Setting test parameters..."
echo 111 > /sys/kernel/a55_params/param1
echo 222 > /sys/kernel/a55_params/param2
echo 333 > /sys/kernel/a55_params/param3
echo 444 > /sys/kernel/a55_params/param4

# 4. 等待并查看日志
echo ""
echo "Waiting for A55 response (5 seconds)..."
sleep 5

echo ""
echo "Recent A55 logs:"
dmesg | grep "A55:" | tail -10

echo ""
echo "Test completed!"
```

## 调试技巧

### 1. 查看共享内存内容

```bash
# 查看物理内存（需要root权限）
sudo devmem 0x80000000      # 查看参数区magic
sudo devmem 0x80000004      # 查看version
sudo devmem 0x80000008      # 查看param1
```

### 2. 启用详细日志

```bash
# 设置内核日志级别
echo 8 > /proc/sys/kernel/printk

# 或使用动态调试
echo 'module a520_sharedmem +p' > /sys/kernel/debug/dynamic_debug/control
```

### 3. 监控共享内存状态

```bash
# 持续监控状态
watch -n 1 'cat /sys/kernel/a55_params/status'
```

## 常见问题

### Q1: 模块加载失败
**A:** 检查共享内存地址是否与设备树配置一致，确保内存未被其他模块使用。

### Q2: A55程序无输出
**A:** 
1. 确认A55程序已正确启动
2. 检查共享内存映射是否正确
3. 验证参数区magic值是否正确初始化

### Q3: 日志丢失
**A:** 
- 查看`overflow_count`字段判断是否缓冲区溢出
- 可以增加`LOG_BUFFER_SIZE`或降低A55打印频率

### Q4: 参数更新不生效
**A:**
- 检查`update_flag`是否正确设置
- 确认内存屏障指令正常工作
- 验证缓存一致性配置

## 性能优化建议

1. **调整轮询间隔**: 修改`log_reader_thread`中的`msleep(100)`
2. **增加缓冲区大小**: 根据日志量调整`LOG_BUFFER_SIZE`
3. **使用中断通知**: 替代轮询机制，可以使用硬件中断
4. **缓存配置**: 确保共享内存区域配置为non-cacheable或正确处理缓存一致性

## 内存地址配置

**重要**: 以下地址需要根据你的实际硬件配置修改：

- `SHARED_MEM_BASE`: 0x80000000 (共享内存基地址)
- A55程序运行地址: 0x82000000 (在linker script中)
- 栈地址: 0x81000000 (在startup.S中)

## 许可证

GPL v2 (内核模块)
