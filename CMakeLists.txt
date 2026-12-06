# 规定运行本项目所需的最低 CMake 版本，防止旧版本不认识后面的现代语法
cmake_minimum_required(VERSION 3.16)

# 定义项目名称，LANGUAGES CXX 表示本项目只用 C++ 编译器（若以后要编 .c 文件需改为 C CXX）
project(MiniStoreEngine LANGUAGES CXX)

# 去 Linux 系统中查找已安装的 zlib 压缩库；REQUIRED 表示找不到就直接报错中止
find_package(ZLIB REQUIRED)

# ---------- 基础配置 ----------

# 全局要求使用 C++17（对应 g++ -std=c++17）
set(CMAKE_CXX_STANDARD 17)

# 强制编译器必须支持 C++17，不允许悄悄降级到 C++14/11
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# 关闭编译器私有扩展（使用标准 -std=c++17，而不是 -std=gnu++17）
set(CMAKE_CXX_EXTENSIONS OFF)

# 定义一个布尔开关，默认 OFF；配置时可用 -DENABLE_TSAN=ON 打开
option(ENABLE_TSAN "Enable ThreadSanitizer" OFF)

# 查找多线程库时优先使用标准的 -pthread 标志，而不是老式的 -lpthread
set(THREADS_PREFER_PTHREAD_FLAG ON)
find_package(Threads REQUIRED)

# [核心概念] INTERFACE 库：不编译任何源码，也不生成 .a/.so 文件，
# 相当于一个“纯配置包”，专门用来打包编译/链接选项，谁链接它谁就继承这些选项。
add_library(ministore_options INTERFACE)

# 判断当前编译器是否为 GCC (GNU) 或 Clang
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    # 给配置包绑定警告选项；INTERFACE 表示“我自己不用，只传给链接我的 Target”
    target_compile_options(ministore_options INTERFACE
        -Wall
        -Wextra
        -Wpedantic
    )
endif()

# 如果配置阶段开启了 TSan（线程数据竞争检测器）
if(ENABLE_TSAN)
    if(NOT CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
        # 打印错误并立刻终止配置
        message(FATAL_ERROR "TSan requires GCC or Clang")
    endif()

    # 编译期选项：开启线程检测、带调试符号(-g)、开轻度优化(-O1)、保留栈帧指针以便准确打印调用栈
    target_compile_options(ministore_options INTERFACE
        -fsanitize=thread
        -g
        -O1
        -fno-omit-frame-pointer
    )

    # 链接期选项：把 TSan 运行时库链接进最终程序
    target_link_options(ministore_options INTERFACE
        -fsanitize=thread
    )
endif()

# ---------- 引擎库 ----------

# 定义一个字符串列表变量，存放引擎的所有核心源文件；以后新增引擎 .cc 文件直接往这里加
set(MINISTORE_SOURCES
    storeEngine.cc
    compaction.cc
    SSTable.cc
    memTable.cc
    WAL.cc
    common/checksum.cc
    common/coding.cc
)

# 封装函数（类似 C++ 函数，有独立局部作用域）；参数 target 是要生成的库名
function(add_ministore_library target)
    # 把列表里的源码编译打包成一个静态库（生成 lib<target>.a）
    # ${变量名} 表示取出变量的实际值
    add_library(${target} STATIC ${MINISTORE_SOURCES})

    # 绑定头文件搜索路径（对应 g++ -I<当前CMakeLists所在目录>）
    # PUBLIC：引擎自己编译要用到，外部链接引擎的测试程序也能 #include 这里的头文件
    target_include_directories(${target} PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}"
    )

    # 声明依赖图连线：
    # PUBLIC  = 自己用，且自动传递给所有链接本库的程序（警告选项、多线程支持）
    # PRIVATE = 仅本库内部 .cc 实现使用，对外隐藏（外部测试不需要直接调 zlib）
    target_link_libraries(${target} PUBLIC
        ministore_options
        Threads::Threads

        PRIVATE
            ZLIB::ZLIB
    )
endfunction()

# 调用函数：构建普通版静态库 libministore_core.a
add_ministore_library(ministore_core)

# 调用函数：构建故障注入版静态库 libministore_core_crash.a
# 因为需要带着不同的宏重新编译源码，所以单独造一个 Target 隔离
add_ministore_library(ministore_core_crash)

# 给故障注入版绑定预处理器宏（等价于编译时加 -DMINISTORE_CRASH_TEST）
target_compile_definitions(ministore_core_crash PUBLIC
    MINISTORE_CRASH_TEST
)

# ---------- 创建可执行程序 ----------

# 封装函数：把“生成可执行文件 + 链接指定库”两步合成一行
# 形参：target=程序名，source=测试源码路径，library=要链接的引擎库 Target
function(add_ministore_program target source library)
    add_executable(${target} ${source})
    # PRIVATE：可执行程序是依赖图终点，不需要再往外传递依赖
    target_link_libraries(${target} PRIVATE ${library})
endfunction()

# 以下调用上述函数，批量创建各个测试程序和性能测试程序（CMake 函数参数用空格/换行分隔，不用逗号）
add_ministore_program(
    compaction_test tests/compaction_test.cpp ministore_core
)

add_ministore_program(
    restart_test tests/restart_test.cpp ministore_core
)

add_ministore_program(
    store_engine_test tests/storeEngine_test.cpp ministore_core
)

add_ministore_program(
    sstable_test tests/test.cpp ministore_core
)

add_ministore_program(
    recoveryTest tests/recoveryTest.cpp ministore_core
)

# 注意：崩溃测试链接的是带宏的 ministore_core_crash
add_ministore_program(
    crash_compaction_test
    crash_compaction_test.cpp
    ministore_core_crash
)

add_ministore_program(
    compaction_benchmark
    compaction_benchmark.cpp
    ministore_core
)

# ---------- 注册自动测试 ----------

# 开启 CMake 内置的测试框架 CTest，之后才能用 add_test 和 ctest 命令
enable_testing()

# 封装函数：把可执行程序注册进 CTest，并通过自定义脚本 RunTest.cmake 统一准备测试目录和参数
# kind 决定如何给测试程序传参数：
#   restart：先 write，再 reopen
#   engine ：传入一个新的数据目录
#   sstable：传入一个尚不存在的 SSTable 文件路径
function(register_ministore_test target kind)
    add_test(
        NAME ${target}
        # ${CMAKE_COMMAND} 是 cmake 可执行文件本身；-P 表示以“脚本模式”运行后面的 .cmake 文件
        # -DKEY=VALUE 用来给脚本传入参数
        # $<TARGET_FILE:${target}> 是生成器表达式，编译完成后自动替换为该程序的真实二进制路径
        COMMAND "${CMAKE_COMMAND}"
            "-DTEST_PROGRAM=$<TARGET_FILE:${target}>"
            "-DTEST_NAME=${target}"
            "-DTEST_KIND=${kind}"
            "-DTEST_ROOT=${CMAKE_CURRENT_BINARY_DIR}/test-runs"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/RunTest.cmake"
    )
endfunction()

register_ministore_test(compaction_test restart)
register_ministore_test(restart_test restart)
register_ministore_test(store_engine_test engine)
register_ministore_test(sstable_test sstable)
register_ministore_test(recoveryTest engine)

# crash_compaction_test 仍由原来的崩溃测试脚本驱动。
# compaction_benchmark 是性能测试，不注册进普通 CTest。

add_ministore_program(
    background_compaction_test
    background_compaction_test.cpp
    ministore_core
)

register_ministore_test(background_compaction_test engine)

# 单独给后台压缩测试设置 120 秒超时，防止死锁或跑太久卡住 CTest
set_tests_properties(background_compaction_test PROPERTIES
    TIMEOUT 120
)

# 手动写法示例（等价于上面封装函数展开后的样子，且不需要 RunTest.cmake 传参，直接运行可执行文件）
add_executable(crc32_test tests/crc32_test.cpp)
target_link_libraries(crc32_test PRIVATE ministore_core)
add_test(NAME crc32_test COMMAND crc32_test)