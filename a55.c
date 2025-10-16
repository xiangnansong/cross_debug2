/* a55_main.c - A55裸机程序 */
#include <stdint.h>
#include <stddef.h>
#include <stdarg.h>
#include "shared_mem.h"

/* 共享内存指针 */
static volatile struct shared_params *params;
static volatile struct log_area *log_area;

/* 简单的字符串长度函数 */
static size_t strlen(const char *s)
{
    size_t len = 0;
    while (s[len])
        len++;
    return len;
}

/* 简单的数字转字符串 */
static int uint_to_str(uint32_t num, char *buf, int base)
{
    char tmp[32];
    int i = 0, j = 0;
    
    if (num == 0) {
        buf[0] = '0';
        buf[1] = '\0';
        return 1;
    }
    
    while (num > 0) {
        int digit = num % base;
        tmp[i++] = (digit < 10) ? ('0' + digit) : ('a' + digit - 10);
        num /= base;
    }
    
    while (i > 0)
        buf[j++] = tmp[--i];
    
    buf[j] = '\0';
    return j;
}

/* 初始化日志系统 */
static void log_init(void)
{
    log_area = (volatile struct log_area *)((char *)SHARED_MEM_BASE + LOG_AREA_OFFSET);
    
    /* 等待Linux侧初始化 */
    while (log_area->header.magic != LOG_MAGIC) {
        /* 简单延迟 */
        for (volatile int i = 0; i < 1000000; i++);
    }
}

/* 简单的自旋锁获取 */
static void spinlock_lock(volatile uint32_t *lock)
{
    while (__sync_lock_test_and_set(lock, 1)) {
        /* 自旋等待 */
        __asm__ __volatile__("yield");
    }
    DMB();
}

/* 自旋锁释放 */
static void spinlock_unlock(volatile uint32_t *lock)
{
    DMB();
    __sync_lock_release(lock);
}

/* 向共享日志缓冲区写入 */
static void log_write(const char *str)
{
    size_t len = strlen(str);
    uint32_t write_off, space_avail;
    
    spinlock_lock(&log_area->header.lock);
    
    write_off = log_area->header.write_offset;
    uint32_t read_off = log_area->header.read_offset;
    
    /* 计算可用空间 */
    if (write_off >= read_off) {
        space_avail = LOG_BUFFER_SIZE - write_off;
        if (space_avail < len && read_off > 0) {
            /* 环形缓冲区回绕 */
            write_off = 0;
            space_avail = read_off;
        }
    } else {
        space_avail = read_off - write_off;
    }
    
    /* 检查是否有足够空间 */
    if (len > space_avail) {
        log_area->header.overflow_count++;
        spinlock_unlock(&log_area->header.lock);
        return;
    }
    
    /* 写入日志 */
    for (size_t i = 0; i < len; i++) {
        ((volatile char *)log_area->buffer)[write_off] = str[i];
        write_off = (write_off + 1) % LOG_BUFFER_SIZE;
    }
    
    DSB();
    log_area->header.write_offset = write_off;
    DSB();
    
    spinlock_unlock(&log_area->header.lock);
}

/* 简单的printf实现 */
void a55_printf(const char *fmt, ...)
{
    char buffer[256];
    char *ptr = buffer;
    const char *p = fmt;
    va_list args;
    
    va_start(args, fmt);
    
    while (*p) {
        if (*p == '%') {
            p++;
            if (*p == 'u') {
                uint32_t val = va_arg(args, uint32_t);
                char num_buf[32];
                uint_to_str(val, num_buf, 10);
                char *np = num_buf;
                while (*np)
                    *ptr++ = *np++;
            } else if (*p == 'd') {
                int val = va_arg(args, int);
                if (val < 0) {
                    *ptr++ = '-';
                    val = -val;
                }
                char num_buf[32];
                uint_to_str((uint32_t)val, num_buf, 10);
                char *np = num_buf;
                while (*np)
                    *ptr++ = *np++;
            } else if (*p == 'x') {
                uint32_t val = va_arg(args, uint32_t);
                char num_buf[32];
                uint_to_str(val, num_buf, 16);
                char *np = num_buf;
                while (*np)
                    *ptr++ = *np++;
            } else if (*p == 's') {
                char *str = va_arg(args, char*);
                while (*str)
                    *ptr++ = *str++;
            } else {
                *ptr++ = *p;
            }
            p++;
        } else {
            *ptr++ = *p++;
        }
    }
    
    *ptr = '\0';
    va_end(args);
    
    log_write(buffer);
}

/* 读取参数 */
static int read_params(void)
{
    uint32_t old_flag;
    
    /* 检查魔数 */
    if (params->magic != PARAM_MAGIC) {
        return -1;
    }
    
    /* 检查更新标志 */
    DMB();
    old_flag = params->update_flag;
    
    if (old_flag == 1) {
        /* 参数已更新 */
        DMB();
        a55_printf("[A55] Parameters updated:\n");
        a55_printf("  param1 = %u\n", params->param1);
        a55_printf("  param2 = %u\n", params->param2);
        a55_printf("  param3 = %u\n", params->param3);
        a55_printf("  param4 = %u\n", params->param4);
        
        /* 清除更新标志 */
        params->update_flag = 0;
        DSB();
        
        return 1;
    }
    
    return 0;
}

/* 初始化参数系统 */
static void params_init(void)
{
    params = (volatile struct shared_params *)((char *)SHARED_MEM_BASE + PARAM_AREA_OFFSET);
    
    /* 等待Linux侧初始化 */
    while (params->magic != PARAM_MAGIC) {
        /* 简单延迟 */
        for (volatile int i = 0; i < 1000000; i++);
    }
}

/* 简单延迟函数 */
static void delay_ms(uint32_t ms)
{
    /* 假设CPU频率为1GHz，这是一个粗略的延迟 */
    for (volatile uint32_t i = 0; i < ms * 100000; i++);
}

/* 用户应用逻辑 */
void application_task(void)
{
    uint32_t counter = 0;
    
    while (1) {
        /* 读取参数 */
        read_params();
        
        /* 执行一些任务 */
        if (counter % 10 == 0) {
            a55_printf("[A55] Running... counter=%u\n", counter);
            
            /* 使用参数进行计算示例 */
            uint32_t result = params->param1 + params->param2;
            a55_printf("[A55] Computed: param1 + param2 = %u\n", result);
        }
        
        counter++;
        delay_ms(1000);  /* 1秒延迟 */
    }
}

/* 主函数 */
void a55_main(void)
{
    /* 初始化参数系统 */
    params_init();
    
    /* 初始化日志系统 */
    log_init();
    
    a55_printf("[A55] Bare-metal program started\n");
    a55_printf("[A55] Shared memory base: 0x%x\n", SHARED_MEM_BASE);
    
    /* 运行应用任务 */
    application_task();
    
    /* 不应该到达这里 */
    while (1);
}

/* 启动代码入口（简化版） */
void _start(void)
{
    /* 初始化BSS段等操作在这里 */
    
    /* 跳转到主函数 */
    a55_main();
}