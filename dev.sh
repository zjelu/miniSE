#!/usr/bin/env bash
# ↑ Shebang：告诉 Linux 系统用环境变量里的 bash 来解释执行本脚本

# ---------- 常用命令速查 ----------
# 配置 Debug 项目                 ./dev.sh config
# 编译全部                        ./dev.sh build
# 编译 compaction_test            ./dev.sh target compaction_test
# 编译 recoveryTest               ./dev.sh target recoveryTest
# 运行全部测试                     ./dev.sh test
# 只运行 compaction_test          ./dev.sh test-one compaction_test
# 查看注册的测试                   ./dev.sh list
# 使用 GDB 调试 compaction_test   ./dev.sh debug compaction_test

# Bash 严格模式（防呆三件套）：
# -e          ：任意一条命令返回非 0（失败）就立刻退出，不继续往下执行
# -u          ：引用了未定义的变量时直接报错，防止空变量引发误删等事故
# -o pipefail ：管道（A | B）中只要前面有命令失败，整条管道就算失败
set -euo pipefail

# $0 相当于 C++ 的 argv[0]（脚本自身路径）；dirname 取出它所在目录
# cd 切过去后，无论你在终端哪个目录调用 ./dev.sh，相对路径都以项目根目录为准
cd "$(dirname "$0")"

# 定义脚本常量（注意：Bash 赋值时等号两边绝对不能有空格！）
BUILD_DIR="build"
JOBS=2

# $2 相当于 argv[2]；"${2:-默认值}" 类似 C++ 的三目运算符：
# 如果用户传了第 2 个参数就用它，没传就默认用 "compaction_test"
TARGET="${2:-compaction_test}"

# case ... in ... esac 相当于 C++ 的 switch (argv[1])
# "${1:-}" 保证即使没传参数（$1 为空），也不会触发上面的 set -u 报错
case "${1:-}" in

    config)
        # 配置期：读取当前目录(-S .)的 CMakeLists.txt，在 build/(-B) 中生成 Debug 模式的 Makefile
        # 末尾的 \ 表示命令太长，折行继续写
        cmake -S . -B "$BUILD_DIR" \
            -DCMAKE_BUILD_TYPE=Debug
        ;; # 相当于 C++ switch 里的 break;

    build)
        # 编译期：驱动底层工具编译所有目标；-j 2 表示开 2 个并发线程加速编译
        cmake --build "$BUILD_DIR" -j "$JOBS"
        ;;

    target)
        # 只编译 --target 指定的单个程序（及其依赖的库），省去全量编译时间
        cmake --build "$BUILD_DIR" \
            --target "$TARGET" -j "$JOBS"
        ;;

    test)
        # 测试期：在 build/ 目录运行所有注册过的测试；只有测试失败时才打印详细输出
        ctest --test-dir "$BUILD_DIR" \
            --output-on-failure
        ;;

    test-one)
        # -R 后跟正则表达式：^ 表示开头，$ 表示结尾，合起来精确匹配单个测试名
        ctest --test-dir "$BUILD_DIR" \
            -R "^${TARGET}$" \
            --output-on-failure
        ;;

    list)
        # -N (show-only)：只列出所有已注册的测试名称，不实际运行
        ctest --test-dir "$BUILD_DIR" -N
        ;;

    debug)
        # 1. 调试前先确保目标程序是最新编译出来的
        cmake --build "$BUILD_DIR" \
            --target "$TARGET" -j "$JOBS"

        # 2. 创建测试运行根目录；-p 表示父目录不存在就自动建，已存在也不报错
        mkdir -p "$BUILD_DIR/test-runs"

        # 3. $(...) 是命令替换，把命令输出结果赋给变量 test_dir
        # mktemp -d 会把 XXXXXX 替换成随机字符，创建一个全新的临时空目录，防止旧数据干扰
        test_dir=$(mktemp -d \
            "$PWD/$BUILD_DIR/test-runs/gdb-XXXXXX")

        # 4. 嵌套 switch：根据不同测试程序的命令行约定，把参数存进 Bash 数组 args=(...)
        case "$TARGET" in
            sstable_test)
                args=("$test_dir/test.sst")
                ;;
            # | 表示逻辑“或”，相当于 C++ switch 里两个 case 穿透共用一段逻辑
            compaction_test|restart_test)
                args=("$test_dir/data" write)
                ;;
            crash_compaction_test)
                args=("$test_dir/data" setup)
                ;;
            # *) 相当于 C++ switch 里的 default:
            *)
                args=("$test_dir/data")
                ;;
        esac

        echo "Debug data: $test_dir"

        # 5. 启动 GDB 调试器：
        # -q       ：静默启动，不打印版权信息
        # -ex      ：启动后自动执行一条 GDB 命令（关掉联网查符号、允许地址随机化、在抛出异常时自动断住）
        # --args   ：把后面的程序路径和参数传给被调试程序；"${args[@]}" 把数组元素原样展开
        gdb -q \
            -ex "set debuginfod enabled off" \
            -ex "set disable-randomization off" \
            -ex "catch throw" \
            --args "./$BUILD_DIR/$TARGET" "${args[@]}"

        echo "调试目录保留在: $test_dir"
        ;;

    # default 分支：当输入了不认识的命令（或没输命令）时，打印帮助信息并以错误码 1 退出
    *)
        echo "Usage: ./dev.sh <command> [target]"
        echo "Commands:"
        echo "  config"
        echo "  build"
        echo "  target [target]"
        echo "  test"
        echo "  test-one [target]"
        echo "  list"
        echo "  debug [target]"
        exit 1
        ;;
esac
