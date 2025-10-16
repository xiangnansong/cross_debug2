/* a520_sharedmem.c - A520 Linux内核模块 */
#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/init.h>
#include <linux/fs.h>
#include <linux/sysfs.h>
#include <linux/kobject.h>
#include <linux/io.h>
#include <linux/slab.h>
#include <linux/kthread.h>
#include <linux/delay.h>
#include "shared_mem.h"

static struct kobject *shm_kobj;
static void __iomem *shared_mem_virt;
static struct task_struct *log_thread;

/* 参数和日志区域指针 */
static struct shared_params *params;
static struct log_area *log_area;

/* 读取参数的sysfs接口 */
static ssize_t param1_show(struct kobject *kobj, struct kobj_attribute *attr, char *buf)
{
    return sprintf(buf, "%u\n", params->param1);
}

static ssize_t param1_store(struct kobject *kobj, struct kobj_attribute *attr,
                            const char *buf, size_t count)
{
    uint32_t val;
    if (kstrtouint(buf, 0, &val))
        return -EINVAL;
    
    params->param1 = val;
    wmb();  /* 写内存屏障 */
    params->update_flag = 1;
    wmb();
    
    pr_info("sharedmem: param1 updated to %u\n", val);
    return count;
}

static ssize_t param2_show(struct kobject *kobj, struct kobj_attribute *attr, char *buf)
{
    return sprintf(buf, "%u\n", params->param2);
}

static ssize_t param2_store(struct kobject *kobj, struct kobj_attribute *attr,
                            const char *buf, size_t count)
{
    uint32_t val;
    if (kstrtouint(buf, 0, &val))
        return -EINVAL;
    
    params->param2 = val;
    wmb();
    params->update_flag = 1;
    wmb();
    
    pr_info("sharedmem: param2 updated to %u\n", val);
    return count;
}

static ssize_t param3_show(struct kobject *kobj, struct kobj_attribute *attr, char *buf)
{
    return sprintf(buf, "%u\n", params->param3);
}

static ssize_t param3_store(struct kobject *kobj, struct kobj_attribute *attr,
                            const char *buf, size_t count)
{
    uint32_t val;
    if (kstrtouint(buf, 0, &val))
        return -EINVAL;
    
    params->param3 = val;
    wmb();
    params->update_flag = 1;
    wmb();
    
    pr_info("sharedmem: param3 updated to %u\n", val);
    return count;
}

static ssize_t param4_show(struct kobject *kobj, struct kobj_attribute *attr, char *buf)
{
    return sprintf(buf, "%u\n", params->param4);
}

static ssize_t param4_store(struct kobject *kobj, struct kobj_attribute *attr,
                            const char *buf, size_t count)
{
    uint32_t val;
    if (kstrtouint(buf, 0, &val))
        return -EINVAL;
    
    params->param4 = val;
    wmb();
    params->update_flag = 1;
    wmb();
    
    pr_info("sharedmem: param4 updated to %u\n", val);
    return count;
}

/* 状态查看接口 */
static ssize_t status_show(struct kobject *kobj, struct kobj_attribute *attr, char *buf)
{
    return sprintf(buf, "Magic: 0x%08x\nVersion: 0x%08x\n"
                        "Param1: %u\nParam2: %u\nParam3: %u\nParam4: %u\n"
                        "Update Flag: %u\nLog Overflow: %u\n",
                   params->magic, params->version,
                   params->param1, params->param2, params->param3, params->param4,
                   params->update_flag, log_area->header.overflow_count);
}

/* 定义sysfs属性 */
static struct kobj_attribute param1_attr = __ATTR_RW(param1);
static struct kobj_attribute param2_attr = __ATTR_RW(param2);
static struct kobj_attribute param3_attr = __ATTR_RW(param3);
static struct kobj_attribute param4_attr = __ATTR_RW(param4);
static struct kobj_attribute status_attr = __ATTR_RO(status);

static struct attribute *shm_attrs[] = {
    &param1_attr.attr,
    &param2_attr.attr,
    &param3_attr.attr,
    &param4_attr.attr,
    &status_attr.attr,
    NULL,
};

static struct attribute_group shm_attr_group = {
    .attrs = shm_attrs,
};

/* 日志读取线程 */
static int log_reader_thread(void *data)
{
    uint32_t read_off, write_off;
    char log_buf[256];
    int len;
    
    pr_info("sharedmem: log reader thread started\n");
    
    while (!kthread_should_stop()) {
        rmb();  /* 读内存屏障 */
        read_off = log_area->header.read_offset;
        write_off = log_area->header.write_offset;
        
        if (read_off != write_off) {
            /* 有新日志 */
            if (write_off > read_off) {
                len = min((uint32_t)(write_off - read_off), (uint32_t)sizeof(log_buf) - 1);
            } else {
                /* 环形缓冲区回绕 */
                len = min((uint32_t)(LOG_BUFFER_SIZE - read_off), (uint32_t)sizeof(log_buf) - 1);
            }
            
            memcpy(log_buf, &log_area->buffer[read_off], len);
            log_buf[len] = '\0';
            
            /* 打印日志 */
            pr_info("A55: %s", log_buf);
            
            /* 更新读取偏移 */
            read_off = (read_off + len) % LOG_BUFFER_SIZE;
            wmb();
            log_area->header.read_offset = read_off;
            wmb();
        }
        
        msleep(100);  /* 100ms轮询一次 */
    }
    
    return 0;
}

/* 初始化共享内存 */
static int init_shared_memory(void)
{
    /* 映射物理内存到虚拟地址 */
    shared_mem_virt = ioremap(SHARED_MEM_BASE, SHARED_MEM_SIZE);
    if (!shared_mem_virt) {
        pr_err("sharedmem: failed to ioremap shared memory\n");
        return -ENOMEM;
    }
    
    /* 设置参数区域指针 */
    params = (struct shared_params *)((char *)shared_mem_virt + PARAM_AREA_OFFSET);
    
    /* 初始化参数区域 */
    params->magic = PARAM_MAGIC;
    params->version = PARAM_VERSION;
    params->param1 = 0;
    params->param2 = 0;
    params->param3 = 0;
    params->param4 = 0;
    params->update_flag = 0;
    wmb();
    
    /* 设置日志区域指针 */
    log_area = (struct log_area *)((char *)shared_mem_virt + LOG_AREA_OFFSET);
    
    /* 初始化日志区域 */
    log_area->header.magic = LOG_MAGIC;
    log_area->header.write_offset = 0;
    log_area->header.read_offset = 0;
    log_area->header.overflow_count = 0;
    log_area->header.lock = 0;
    wmb();
    
    pr_info("sharedmem: shared memory initialized at 0x%px\n", shared_mem_virt);
    return 0;
}

static int __init sharedmem_init(void)
{
    int ret;
    
    pr_info("sharedmem: module loading\n");
    
    /* 初始化共享内存 */
    ret = init_shared_memory();
    if (ret)
        return ret;
    
    /* 创建sysfs接口 */
    shm_kobj = kobject_create_and_add("a55_params", kernel_kobj);
    if (!shm_kobj) {
        pr_err("sharedmem: failed to create kobject\n");
        iounmap(shared_mem_virt);
        return -ENOMEM;
    }
    
    ret = sysfs_create_group(shm_kobj, &shm_attr_group);
    if (ret) {
        pr_err("sharedmem: failed to create sysfs group\n");
        kobject_put(shm_kobj);
        iounmap(shared_mem_virt);
        return ret;
    }
    
    /* 创建日志读取线程 */
    log_thread = kthread_run(log_reader_thread, NULL, "a55_log_reader");
    if (IS_ERR(log_thread)) {
        pr_err("sharedmem: failed to create log reader thread\n");
        sysfs_remove_group(shm_kobj, &shm_attr_group);
        kobject_put(shm_kobj);
        iounmap(shared_mem_virt);
        return PTR_ERR(log_thread);
    }
    
    pr_info("sharedmem: module loaded, sysfs at /sys/kernel/a55_params/\n");
    return 0;
}

static void __exit sharedmem_exit(void)
{
    if (log_thread)
        kthread_stop(log_thread);
    
    sysfs_remove_group(shm_kobj, &shm_attr_group);
    kobject_put(shm_kobj);
    
    if (shared_mem_virt)
        iounmap(shared_mem_virt);
    
    pr_info("sharedmem: module unloaded\n");
}

module_init(sharedmem_init);
module_exit(sharedmem_exit);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("Your Name");
MODULE_DESCRIPTION("A520-A55 Shared Memory Communication Driver");
MODULE_VERSION("1.0");