#!/bin/sh
# 包装 arm-none-eabi-gcc，仅在链接调用时把 -lgcc 补到末尾。
#
# 起因：GCC 14 的 -Os 会为密集的常量比较（sender.c 里的 op 分发）生成
# __gnu_thumb1_case_uqi 等 thumb1 跳表辅助函数，这些函数由 libgcc 提供。
# 而 firmware/**/nrf51822/Makefile 用 -nostdlib 链接，-nostdlib 同时去掉了
# 默认的 -lgcc，于是链接报：
#   undefined reference to `__gnu_thumb1_case_uqi'
#
# 之所以不直接改 Makefile：保持固件源码与上游一致，便于以后同步 fork。
# 之所以必须加在命令末尾：-l 是顺序敏感的，放在目标文件之前静态库不会被重扫。
#
# 由 .github/workflows/build-firmware.yml 安装到 PATH 前置目录，
# 真实编译器路径通过 REAL_ARM_GCC 传入。

if [ -z "${REAL_ARM_GCC:-}" ]; then
    echo "arm-none-eabi-gcc wrapper: REAL_ARM_GCC is not set" >&2
    exit 1
fi

linking=1
for arg in "$@"; do
    case "$arg" in
        -c|-S|-E|-M|-MM|-MMD|-MD) linking=0 ;;
    esac
done

if [ "$linking" -eq 1 ]; then
    exec "$REAL_ARM_GCC" "$@" -lgcc
fi
exec "$REAL_ARM_GCC" "$@"
