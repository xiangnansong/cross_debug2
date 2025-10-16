#!/bin/bash
# test_suite.sh - 完整的测试套件

set -e

SYSFS_PATH="/sys/kernel/a55_params"
MODULE_NAME="a520_sharedmem"

# 颜色输出
RED='\033[0;31m'
GREEN='\033[0;32m'
YELLOW='\033[1;33m'
NC='\033[0m' # No Color

print_success() {
    echo -e "${GREEN}[✓]${NC} $1"
}

print_error() {
    echo -e "${RED}[✗]${NC} $1"
}

print_info() {
    echo -e "${YELLOW}[i]${NC} $1"
}

# 测试1: 检查模块是否加载
test_module_loaded() {
    print_info "Test 1: Checking if module is loaded..."
    if lsmod | grep -q "$MODULE_NAME"; then
        print_success "Module $MODULE_NAME is loaded"
        return 0
    else
        print_error "Module $MODULE_NAME is not loaded"
        return 1
    fi
}

# 测试2: 检查sysfs接口
test_sysfs_interface() {
    print_info "Test 2: Checking sysfs interface..."
    
    if [ ! -d "$SYSFS_PATH" ]; then
        print_error "Sysfs path $SYSFS_PATH does not exist"
        return 1
    fi
    
    local files=("param1" "param2" "param3" "param4" "status")
    for file in "${files[@]}"; do
        if [ ! -f "$SYSFS_PATH/$file" ]; then
            print_error "File $file not found"
            return 1
        fi
    done
    
    print_success "All sysfs files exist"
    return 0
}

# 测试3: 读取当前状态
test_read_status() {
    print_info "Test 3: Reading current status..."
    echo "----------------------------------------"
    cat "$SYSFS_PATH/status"
    echo "----------------------------------------"
    print_success "Status read successfully"
}

# 测试4: 写入参数
test_write_params() {
    print_info "Test 4: Writing parameters..."
    
    local test_values=(123 456 789 1011)
    local params=("param1" "param2" "param3" "param4")
    
    for i in {0..3}; do
        echo "${test_values[$i]}" > "$SYSFS_PATH/${params[$i]}"
        local read_val=$(cat "$SYSFS_PATH/${params[$i]}")
        
        if [ "$read_val" -eq "${test_values[$i]}" ]; then
            print_success "${params[$i]} = $read_val"
        else
            print_error "${params[$i]} mismatch: expected ${test_values[$i]}, got $read_val"
            return 1
        fi
    done
    
    return 0
}

# 测试5: 监控日志输出
test_monitor_logs() {
    print_info "Test 5: Monitoring A55 logs for 10 seconds..."
    print_info "Press Ctrl+C to stop early"
    
    timeout 10 dmesg -w | grep --line-buffered "A55:" || true
    
    print_success "Log monitoring completed"
}

# 测试6: 压力测试
test_stress() {
    print_info "Test 6: Stress test - rapid parameter updates..."
    
    for i in {1..50}; do
        echo $((i * 10)) > "$SYSFS_PATH/param1"
        echo $((i * 20)) > "$SYSFS_PATH/param2"
        usleep 100000  # 100ms
        
        if [ $((i % 10)) -eq 0 ]; then
            print_info "Completed $i iterations..."
        fi
    done
    
    print_success "Stress test completed"
    
    # 检查溢出计数
    print_info "Checking overflow count..."
    cat "$SYSFS_PATH/status" | grep "Overflow"
}

# 测试7: 边界值测试
test_boundary_values() {
    print_info "Test 7: Testing boundary values..."
    
    # 测试最大值
    echo 4294967295 > "$SYSFS_PATH/param1"  # UINT32_MAX
    print_success "Max value test passed"
    
    # 测试零值
    echo 0 > "$SYSFS_PATH/param1"
    print_success "Zero value test passed"
    
    # 恢复正常值
    echo 100 > "$SYSFS_PATH/param1"
}

# 主测试流程
main() {
    echo "======================================"
    echo "  A55-A520 Communication Test Suite"
    echo "======================================"
    echo ""
    
    # 运行所有测试
    test_module_loaded || exit 1
    echo ""
    
    test_sysfs_interface || exit 1
    echo ""
    
    test_read_status
    echo ""
    
    test_write_params || exit 1
    echo ""
    
    test_boundary_values || exit 1
    echo ""
    
    # 可选的交互测试
    read -p "Run log monitoring test? (y/n) " -n 1 -r
    echo ""
    if [[ $REPLY =~ ^[Yy]$ ]]; then
        test_monitor_logs
        echo ""
    fi
    
    read -p "Run stress test? (y/n) " -n 1 -r
    echo ""
    if [[ $REPLY =~ ^[Yy]$ ]]; then
        test_stress
        echo ""
    fi
    
    echo "======================================"
    print_success "All tests completed successfully!"
    echo "======================================"
}

# 如果直接运行脚本
if [ "${BASH_SOURCE[0]}" == "${0}" ]; then
    if [ "$EUID" -ne 0 ]; then 
        print_error "Please run as root (sudo)"
        exit 1
    fi
    
    main "$@"
fi


# ==========================================
# 以下是一些实用的辅助脚本
# ==========================================

# 监控脚本: monitor_a55.sh
cat > monitor_a55.sh << 'EOF'
#!/bin/bash
# 持续监控A55状态和日志

SYSFS_PATH="/sys/kernel/a55_params"

echo "Monitoring A55 Communication..."
echo "Press Ctrl+C to stop"
echo ""

# 在后台监控状态变化
while true; do
    clear
    echo "========================================="
    echo "  A55 Communication Monitor"
    echo "  $(date)"
    echo "========================================="
    echo ""
    
    echo "Parameters:"
    echo "  param1: $(cat $SYSFS_PATH/param1)"
    echo "  param2: $(cat $SYSFS_PATH/param2)"
    echo "  param3: $(cat $SYSFS_PATH/param3)"
    echo "  param4: $(cat $SYSFS_PATH/param4)"
    echo ""
    
    echo "Status:"
    cat $SYSFS_PATH/status
    echo ""
    
    echo "Recent A55 Logs:"
    echo "----------------------------------------"
    dmesg | grep "A55:" | tail -5
    echo ""
    
    sleep 2
done
EOF
chmod +x monitor_a55.sh


# 配置脚本: set_params.sh
cat > set_params.sh << 'EOF'
#!/bin/bash
# 快速设置参数

SYSFS_PATH="/sys/kernel/a55_params"

if [ $# -ne 4 ]; then
    echo "Usage: $0 <param1> <param2> <param3> <param4>"
    echo "Example: $0 100 200 300 400"
    exit 1
fi

echo "Setting parameters:"
echo "  param1 = $1"
echo "  param2 = $2"
echo "  param3 = $3"
echo "  param4 = $4"

echo $1 > $SYSFS_PATH/param1
echo $2 > $SYSFS_PATH/param2
echo $3 > $SYSFS_PATH/param3
echo $4 > $SYSFS_PATH/param4

echo "Parameters updated successfully!"
echo ""
echo "Current status:"
cat $SYSFS_PATH/status
EOF
chmod +x set_params.sh


# 日志收集脚本: collect_logs.sh
cat > collect_logs.sh << 'EOF'
#!/bin/bash
# 收集A55相关日志

OUTPUT_FILE="a55_logs_$(date +%Y%m%d_%H%M%S).log"

echo "Collecting A55 logs to $OUTPUT_FILE..."

{
    echo "======================================"
    echo "A55 Log Collection"
    echo "Date: $(date)"
    echo "======================================"
    echo ""
    
    echo "System Information:"
    uname -a
    echo ""
    
    echo "Module Information:"
    lsmod | grep a520_sharedmem
    modinfo a520_sharedmem.ko 2>/dev/null || echo "Module file not found"
    echo ""
    
    echo "Current Parameters:"
    cat /sys/kernel/a55_params/status
    echo ""
    
    echo "Kernel Messages (A55 related):"
    dmesg | grep -E "(A55|sharedmem|a520_sharedmem)"
    echo ""
    
    echo "======================================"
    echo "End of Log Collection"
    echo "======================================"
} > "$OUTPUT_FILE"

echo "Logs saved to $OUTPUT_FILE"
EOF
chmod +x collect_logs.sh

echo ""
echo "Additional scripts created:"
echo "  - monitor_a55.sh: Real-time monitoring"
echo "  - set_params.sh: Quick parameter setting"
echo "  - collect_logs.sh: Log collection"