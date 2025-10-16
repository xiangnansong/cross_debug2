/* shared_mem.h - 共享内存结构定义 */
#ifndef SHARED_MEM_H
#define SHARED_MEM_H

#include <stdint.h>

/* 共享内存基地址 - 需要根据实际硬件配置修改 */
#define SHARED_MEM_BASE     0x80000000
#define SHARED_MEM_SIZE     (1024 * 1024)  /* 1MB */

/* 内存布局 */
#define PARAM_AREA_OFFSET   0x0000
#define PARAM_AREA_SIZE     0x1000          /* 4KB 参数区 */
#define LOG_AREA_OFFSET     0x1000
#define LOG_AREA_SIZE       (512 * 1024)   /* 512KB 日志区 */

/* 日志缓冲区大小 */
#define LOG_BUFFER_SIZE     (LOG_AREA_SIZE - sizeof(struct log_header))

/* 参数结构体 */
struct shared_params {
    uint32_t magic;              /* 魔数，用于校验 */
    uint32_t version;            /* 版本号 */
    uint32_t param1;             /* 参数1 */
    uint32_t param2;             /* 参数2 */
    uint32_t param3;             /* 参数3 */
    uint32_t param4;             /* 参数4 */
    uint32_t update_flag;        /* 更新标志: 0=未更新, 1=已更新 */
    uint32_t reserved[25];       /* 保留字段 */
};

/* 日志头部结构 */
struct log_header {
    uint32_t magic;              /* 魔数 */
    uint32_t write_offset;       /* 写入偏移 */
    uint32_t read_offset;        /* 读取偏移 */
    uint32_t overflow_count;     /* 溢出计数 */
    uint32_t lock;               /* 简单的自旋锁 */
};

/* 日志区域完整结构 */
struct log_area {
    struct log_header header;
    char buffer[LOG_BUFFER_SIZE];
};

/* 魔数定义 */
#define PARAM_MAGIC         0x5041524D  /* "PARM" */
#define LOG_MAGIC           0x4C4F4721  /* "LOG!" */
#define PARAM_VERSION       0x00010000  /* 版本 1.0 */

/* 内存屏障宏 - 根据架构调整 */
#ifdef __aarch64__
    #define DMB()   __asm__ __volatile__ ("dmb sy" : : : "memory")
    #define DSB()   __asm__ __volatile__ ("dsb sy" : : : "memory")
    #define ISB()   __asm__ __volatile__ ("isb" : : : "memory")
#else
    #define DMB()   __asm__ __volatile__ ("" : : : "memory")
    #define DSB()   __asm__ __volatile__ ("" : : : "memory")
    #define ISB()   __asm__ __volatile__ ("" : : : "memory")
#endif

#endif /* SHARED_MEM_H */