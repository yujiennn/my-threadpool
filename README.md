# 基于可变参模板实现的线程池

一个使用现代C++技术实现的高性能线程池，支持fixed和cached两种模式，跨平台运行。

## 项目概述

本项目实现了一个功能完整的线程池库，从基础版本演进到最终版本，展现了从自定义结果处理到使用标准库的进化过程。项目涵盖了网络编程、多线程编程、系统编程等核心技术，并在不同平台（Windows和Linux）下进行了验证和死锁问题分析。

## 项目结构

```
线程池/
├── 线程池项目-最终版/          # 最终版本（推荐使用）
│   ├── threadpool.h            # 线程池头文件（已内联实现）
│   └── 线程池项目-最终版.cpp   # 测试代码示例
│
├── 线程池/                     # 第一版本（基础实现）
│   ├── threadpool.h            # 线程池头文件
│   ├── threadpool.cpp          # 线程池实现
│   └── 线程池项目测试.cpp      # 测试代码
│
├── README.md                   # 本文件
└── 项目描述.md                 # 详细需求和问题分析
```

## 核心功能

### 1. 可变参模板支持
- ✅ 支持任意函数签名（普通函数、Lambda表达式、成员函数等）
- ✅ 支持任意数量的参数
- ✅ 完美转发参数，零开销抽象

### 2. Future类型返回值
- ✅ 使用C++11 `std::future` 获取任务执行结果
- ✅ 自动类型推导，编译期确定返回类型
- ✅ 支持阻塞等待或超时等待

### 3. 容器管理
- ✅ 使用 `std::unordered_map` 管理线程对象（key为线程ID）
- ✅ 使用 `std::queue` 管理待执行任务
- ✅ 线程安全的队列操作

### 4. 线程同步机制
- ✅ 基于 `condition_variable` 和 `mutex` 实现线程间通信
- ✅ 支持任务队列满/空的条件等待
- ✅ 优雅的线程池关闭机制

### 5. 线程池模式

#### MODE_FIXED（固定线程数模式）
- 初始化时创建固定数量的线程
- 线程数保持不变
- 适合稳定、持续的任务处理

#### MODE_CACHED（动态线程数模式）
- 根据任务数量动态调整线程数
- 支持线程数阈值设置（默认100）
- 空闲线程自动回收（超过60秒无任务自动销毁）
- 适合任务数量波动较大的场景

## 版本对比

### 第一版本 (线程池/)

**特点：**
- 使用自定义 `Result` 类管理任务返回值
- 实现自定义 `Any` 类型实现类型擦除
- 定义任务抽象基类 `Task`，用户继承实现
- 使用 `Semaphore` 信号量同步

**编译和使用：**

Windows（VS2022）：
```bash
# 使用VS2022打开 线程池.sln 直接编译
```

Linux（Ubuntu）- 编译为动态库：
```bash
# 编译为动态库
g++ -std=c++17 -fPIC -shared threadpool.cpp -o libthreadpool.so

# 使用示例编译
g++ -std=c++17 线程池项目测试.cpp -L. -lthreadpool -Wl,-rpath,. -o test
./test
```

**优点：**
- 深入理解线程池内部机制
- 展示自定义类型系统的实现
- 适合学习和教学

**不足：**
- 需要继承Task类实现任务
- 使用复杂，需要关心Result对象生命周期

### 最终版本 (线程池项目-最终版/)

**特点：**
- 直接支持任意函数和Lambda表达式
- 使用C++标准库的 `std::future` 和 `std::packaged_task`
- 采用可变参模板编程，接口简洁
- 代码内联在头文件中，便于集成

**使用示例：**
```cpp
ThreadPool pool;
pool.start(4);

// 普通函数
int add(int a, int b) { return a + b; }
auto result1 = pool.submitTask(add, 10, 20);

// Lambda表达式
auto result2 = pool.submitTask([](int a, int b) {
    return a * b;
}, 5, 6);

// 成员函数
auto result3 = pool.submitTask(std::mem_fn(&MyClass::method), obj);

// 获取结果
std::cout << result1.get() << std::endl;  // 阻塞等待
```

**优点：**
- 接口清晰简洁，易于使用
- 充分利用C++11标准库
- 支持所有可调用对象

## 技术亮点

### 1. 设计模式
- **Producer-Consumer Pattern**：任务生产者和消费者的同步
- **Object Pool Pattern**：线程对象池管理
- **Template Method Pattern**：线程函数的灵活配置

### 2. 并发编程
- 互斥锁保护共享资源
- 条件变量实现线程唤醒
- 原子操作保证无锁读取线程数等状态
- 完美转发避免不必要的拷贝

### 3. 现代C++特性
- 可变参模板（Variadic Templates）
- 完美转发（Perfect Forwarding）
- 类型推导（Type Deduction）
- 右值引用（Rvalue References）
- 智能指针（Smart Pointers）

## 平台兼容性

| 平台 | 编译器 | 状态 | 说明 |
|------|--------|------|------|
| Windows | VS2022 | ✅ 完全支持 | 直接编译运行 |
| Linux | GCC 7+ | ✅ 完全支持 | 包含标准库即可 |
| macOS | Clang | ✅ 支持 | 需要C++11及以上 |

## 已知问题与解决方案

### 跨平台死锁问题

**问题描述：**
- Windows平台运行正常
- Linux平台运行时发生死锁
- 程序无法正常退出

**调试方法：**
使用GDB调试分析：
```bash
# 启动程序
./test &

# 获取进程ID并attach
gdb attach <PID>

# GDB命令
(gdb) info threads          # 查看所有线程
(gdb) thread <tid>          # 切换到指定线程
(gdb) bt                    # 查看调用栈
(gdb) info lock             # 查看锁信息
```

**根本原因分析：**
Linux和Windows在条件变量和互斥锁的语义实现上存在细微差异，特别是在线程析构和资源释放时的顺序。

**解决方案：**
详见 `项目描述.md` 的分析定位问题部分。

## 使用示例

### 示例1：计算和
```cpp
#include "threadpool.h"
#include <iostream>
#include <future>

int sum(int a, int b, int c) {
    return a + b + c;
}

int main() {
    ThreadPool pool;
    pool.start(4);
    
    auto res1 = pool.submitTask(sum, 1, 2, 3);
    auto res2 = pool.submitTask([](int x, int y) {
        return x * y;
    }, 5, 6);
    
    std::cout << "Sum: " << res1.get() << std::endl;      // 输出: 6
    std::cout << "Product: " << res2.get() << std::endl;  // 输出: 30
    
    return 0;
}
```

### 示例2：Cached模式
```cpp
int main() {
    ThreadPool pool;
    pool.setMode(PoolMode::MODE_CACHED);
    pool.start(2);  // 初始2个线程
    
    // 提交大量任务，线程池会自动增加线程
    std::vector<std::future<int>> results;
    for (int i = 0; i < 100; i++) {
        results.push_back(pool.submitTask([i]() {
            std::this_thread::sleep_for(std::chrono::seconds(1));
            return i;
        }));
    }
    
    // 等待所有任务完成
    for (auto& res : results) {
        res.get();
    }
    
    return 0;
}
```

## 编译和运行

### Windows (VS2022)
```bash
# 打开解决方案文件
start 线程池.sln

# 或命令行编译（需配置MSVC环境）
cl /EHsc /std:c++17 线程池项目-最终版.cpp
线程池项目-最终版.exe
```

### Linux (GCC)
```bash
# 编译最终版本
g++ -std=c++17 -pthread 线程池项目-最终版.cpp -o threadpool_final
./threadpool_final

# 编译为库（第一版本）
cd 线程池
g++ -std=c++17 -fPIC -shared threadpool.cpp -o libthreadpool.so
g++ -std=c++17 -pthread 线程池项目测试.cpp -L. -lthreadpool -Wl,-rpath,. -o threadpool_v1
./threadpool_v1
```

### macOS (Clang)
```bash
clang++ -std=c++17 -stdlib=libc++ -pthread 线程池项目-最终版.cpp -o threadpool
./threadpool
```

## 性能参数

默认配置（可根据需求调整）：
- **TASK_MAX_THRESHOLD**: 2 （任务队列最大任务数）
- **THREAD_MAX_THRESHOLD**: 100 （cached模式最大线程数）
- **THREAD_MAX_IDLE_TIME**: 60 秒 （cached模式线程最大空闲时间）

## 学习资源

本项目涵盖的核心概念：
- C++11/17 多线程编程
- Modern C++ 设计模式
- 可变参模板和完美转发
- 系统编程与跨平台开发
- 并发编程的死锁分析与调试

## 项目需求

完整的项目需求和分析请参见 [项目描述.md](项目描述.md)

## 许可证

MIT License - 详见 [LICENSE](LICENSE) 文件

## 作者

基于C++多线程编程最佳实践的教学项目

## 相关资源

- C++ Concurrency in Action (Anthony Williams)
- Modern C++ Design (Andrei Alexandrescu)
- GDB 调试指南

---

**最后更新**：2026年2月14日
