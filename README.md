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

## 系统架构与类设计

### 第一版本的类关系

**核心类及其职责：**

| 类名 | 职责 | 关键成员 |
|-----|------|--------|
| **ThreadPool** | 线程池管理器，协调所有线程执行任务 | threads_(线程映射), taskQue_(任务队列), notEmpty_(非空条件), notFull_(队满条件) |
| **Thread** | 线程封装，每个线程对象对应一个操作系统线程 | func(线程函数), threadId_(线程ID) |
| **Task** | 任务抽象基类，用户继承实现具体任务 | result_(结果对象指针), run()(纯虚函数) |
| **Result** | 结果容器，存储任务执行完成后的返回值 | any_(任意类型值), sem_(信号量), isValid_(有效性标志) |
| **Any** | 类型擦除容器，存储任意类型的数据 | base_(基类指针), Derive(派生模板类) |
| **Semaphore** | 信号量，用于同步线程 | resLimit_(资源计数), mtx_(互斥锁), cond_(条件变量) |

**类关系流程：**
```
ThreadPool
  ├─ 创建和管理 → Thread（操作系统线程）
  ├─ 管理 → Task队列（用户提交的任务）
  └─ 为每个Task创建 → Result（结果对象）

用户使用流程：
  1. 用户继承Task类 → MyTask
  2. 创建Task对象 → std::make_shared<MyTask>()
  3. 提交到ThreadPool → submitTask(task)
  4. 返回Result对象 → Result res
  5. 调用res.get() → 阻塞等待任务完成 → 返回Any类型结果
```

### 最终版本的类关系

**核心类及其职责：**

| 类名 | 职责 | 说明 |
|-----|------|------|
| **ThreadPool** | 线程池主类，使用模板方法实现 | 采用模板函数submitTask支持任意函数签名 |
| **Thread** | 线程包装器，管理单个线程的生命周期 | 使用std::thread进行线程管理 |

**简化的类关系：**
```
ThreadPool
  ├─ 创建和管理 → Thread对象
  ├─ 管理 → std::function<void()>的任务队列
  └─ 使用 → std::packaged_task<>打包任务
           └─ 返回 → std::future<T>给用户

用户使用流程：
  1. 直接调用 → pool.submitTask(func, args...)
  2. 模板推导返回类型 → std::future<ReturnType>
  3. 调用future.get() → 阻塞等待结果
```

## 线程生命周期管理

### 线程的四个生命阶段

#### 阶段1：创建阶段 (Creation)
**时机：** ThreadPool::start(initThreadSize)调用时
**过程：**
- ThreadPool构造N个Thread对象（N = initThreadSize）
- 每个Thread对象保存线程ID和线程函数
- 线程对象存储在unordered_map<threadId, unique_ptr<Thread>>中
- 还未创建操作系统线程，仅包装对象创建完成

#### 阶段2：启动阶段 (Startup)
**时机：** 创建阶段完成后，循环调用thread->start()
**过程：**
- 创建std::thread对象，绑定线程函数threadFunc
- 执行std::thread::detach()，分离线程
- 线程开始独立运行threadFunc，不等待线程结束
- idleThreadSize_计数加1（初始化所有线程为空闲状态）

#### 阶段3：运行阶段 (Running)
**时机：** 线程创建后开始执行

**Fixed模式线程行为：**
```
进入threadFunc()
  └─ 循环直到线程池关闭 (isPoolRunning_ == false)
     ├─ 加锁保护任务队列
     ├─ 等待条件变量notEmpty_（任务队列非空）
     │  ├─ 若有任务 → 取出执行 → idleThreadSize_减1 → 执行任务 → idleThreadSize_加1
     │  └─ 若线程池关闭 → 删除自身 → 唤醒exitCond_ → 退出
     └─ 解锁
```

**Cached模式线程行为：**
```
进入threadFunc()
  └─ 循环直到线程池关闭
     ├─ 加锁
     ├─ 任务队列为空时：
     │  ├─ 条件变量wait_for(1秒)超时 → 检查空闲时间
     │  ├─ 若空闲时间 > 60秒 → 删除自身 → 退出
     │  ├─ 若线程池关闭 → 删除自身 → 退出
     │  └─ 否则继续等待
     ├─ 任务队列非空时：
     │  ├─ 取出任务 → 解锁 → 执行 → 加锁
     │  └─ 更新lastTime(上次执行时间戳)
     └─ 解锁
```

#### 阶段4：销毁阶段 (Destruction)

**线程销毁时机：**
- **Auto-Cleanup (Cached模式)：** 空闲时间超过60秒，线程自主删除
- **Forced-Cleanup (所有模式)：** 线程池析构时强制回收

**销毁过程：**
```
线程池析构 (~ThreadPool)
  ├─ 设置 isPoolRunning_ = false
  ├─ 唤醒所有等待中的线程 (notEmpty_.notify_all())
  ├─ 正在执行的线程继续完成当前任务
  ├─ 阻塞中的线程被唤醒，检查isPoolRunning_
  ├─ 线程从threadFunc()的循环中退出
  ├─ 销毁自身 (threads_.erase(threadid))
  ├─ 唤醒exitCond_(通知析构函数有线程退出)
  └─ 当所有线程都退出时，析构函数继续执行完成
```

### 线程数量的动态变化

**Fixed模式：**
```
时间轴：
启动      |----运行阶段----| 关闭
线程数 N  |  保持 N 条线程  | 回收到0
```

**Cached模式：**
```
时间轴：
启动      |入基础| submitting tasks | idle/回收 | 关闭
线程数    |  M  |    ↑增加↓减少   |  ↓回收     | 0
调整规则  |基础 | 任务数>空闲线程  |60秒空闲   |强制回收
         |线程 | && 线程数<100   |自动删除   |
```

### 关键同步机制

**条件变量的作用：**

| 条件变量 | 用途 | 何时发送信号 |
|---------|------|-----------|
| **notEmpty_** | 线程等待任务队列非空 | 新任务入队时或线程池关闭 |
| **notFull_** | submitTask()等待队列有空位 | 线程取出任务后 |
| **exitCond_** | 线程池等待所有线程退出 | 线程删除自身时 |

**互斥锁保护的资源：**
- `taskQue_` - 任务队列
- `idleThreadSize_` - 空闲线程计数
- `curThreadSize_` - 当前线程总数
- `taskSize_` - 队列中的任务数

**原子操作保证的变量：**
- `isPoolRunning_` - 线程池运行状态标志
- `curThreadSize_` - 当前线程数
- `idleThreadSize_` - 空闲线程数
- `taskSize_` - 任务数量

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

## 类的关系与架构

### 第一版本 (线程池/) - 类关系图

```
┌─────────────┐
│   Semaphore │  (信号量：实现等待和通知机制)
└──────┬──────┘
       │ uses
       │
┌──────▼──────────────┐
│     Result          │  (结果类：存储任务执行结果)
└──────┬──────────────┘
       │ contains
       │
┌──────▼──────────────┐
│   Any (类型擦除)    │  (存储任意类型的值)
└─────────────────────┘

┌─────────────┐
│    Task     │  (任务抽象基类：用户继承实现run())
├─────────────┤
│  + run()    │
└──────┬──────┘
       │ inherited by
       │
   ┌───┴────────────────────┐
   │                        │
┌──▼────────────┐    ┌─────▼─────────┐
│   MyTask      │    │  CustomTask   │  (用户自定义任务)
└───────────────┘    └───────────────┘

┌──────────────────────────┐
│       Thread             │  (线程包装类)
├──────────────────────────┤
│ - threadFunc             │
│ - threadId_              │
├──────────────────────────┤
│ + start()                │
│ + getId()                │
└────────┬─────────────────┘
         │ managed by
         │
┌────────▼──────────────────────┐
│     ThreadPool                │  (线程池核心类)
├───────────────────────────────┤
│ - threads_ (map)              │
│ - taskQue_ (queue)            │
│ - taskQueMtx_ (mutex)         │
│ - notEmpty_ (condition_var)   │
│ - notFull_ (condition_var)    │
│ - exitCond_ (condition_var)   │
├───────────────────────────────┤
│ + start()                     │
│ + submitTask()                │
│ + setMode()                   │
│ + threadFunc()                │
│ - checkRunningState()         │
└───────────────────────────────┘
```

**关键关系说明：**
- **ThreadPool** 包含多个 **Thread** 对象（通过map管理）
- **Thread** 执行 **threadFunc** 方法，从队列中取出 **Task** 执行
- **Task** 执行完毕后，将结果存储到 **Result** 对象中
- **Result** 使用 **Any** 类型存储任意返回值
- **Semaphore** 用于 **Result** 的同步等待

### 最终版本 (线程池项目-最终版/) - 类关系图

```
┌────────────────────────────────────────┐
│         ThreadPool (template)          │
├────────────────────────────────────────┤
│ - threads_ (map<int, Thread*>)         │
│ - taskQue_ (queue<function<void()>>)   │
│ - taskQueMtx_ (mutex)                  │
│ - notEmpty_ (condition_variable)       │
│ - notFull_ (condition_variable)        │
├────────────────────────────────────────┤
│ + submitTask<Func, Args>()             │
│   → std::future<ReturnType>            │
│ + start()                              │
│ + setMode()                            │
│ + threadFunc()                         │
└┬──────────────────────────────────────┘
 │ creates & manages
 │
 ├─────────────────────────────────┐
 │                                 │
 ▼                                 ▼
┌──────────────────┐    ┌─────────────────────────────────┐
│      Thread      │    │  std::packaged_task<ReturnType()>
├──────────────────┤    │  & std::future<ReturnType>
│ - threadFunc     │    │
│ - threadId_      │    │  (由submitTask模板生成)
├──────────────────┤    └─────────────────────────────────┘
│ + start()        │
│ + getId()        │
└──────────────────┘
       │ executes
       │
       ▼
┌──────────────────────────────────┐
│   Task = std::function<void()>   │
│                                  │
│  (lambda: [packaged_task]()      │
│   { (*packaged_task)(); }        │
└──────────────────────────────────┘
```

**关键改进点：**
- 直接使用 **std::future** 替代自定义 **Result**
- 使用 **std::packaged_task** 自动处理返回值
- 使用 **std::function<void()>** 作为任务类型
- 编译期通过可变参模板确定返回类型

## 线程生命周期

### 线程的三个阶段

#### 1. 创建阶段 (线程池初始化)

```
ThreadPool pool;
pool.start(4);  // 创建4个线程

执行流程：
├─ for (int i = 0; i < 4; ++i)
│  ├─ 创建Thread对象，绑定threadFunc函数
│  ├─ 分配线程ID (通过static变量自增)
│  ├─ 存储到threads_容器（unordered_map）
│  └─ threads_[i]->start()  // 实际创建kernel线程
│     └─ std::thread t(func, threadId)
│        └─ t.detach()  // 分离线程，不阻塞主线程
│
└─ idleThreadSize_ = 4  // 初始空闲线程数
```

**关键点：**
- 线程通过 `t.detach()` 分离，不需要join
- 初始所有线程都处于空闲状态
- 线程等待任务队列中的任务

#### 2. 运行阶段 (线程池工作中)

```
线程的状态转换：

[空闲idle] ───submit task──→ [正在执行executing] ───task done──→ [空闲idle]
    │                               │
    │                               └─if (MODE_CACHED && idle>60s)
    │                                  ──→ [退出exit]
    └─if (!isPoolRunning_)
       ──→ [退出exit]

任务提交过程：
user thread          →  submitTask(func, args...)
                    │
                    ├─ lock(taskQueMtx_)
                    ├─ if (taskQue_.size() < threshold)
                    │  └─ 创建packaged_task
                    │  └─ taskQue_.emplace(task)
                    │  └─ notEmpty_.notify_all()  // 唤醒工作线程
                    │
                    ├─ if (MODE_CACHED && need_more_threads)
                    │  └─ 创建新的Thread对象
                    │  └─ ++curThreadSize_
                    │
                    └─ return std::future<ReturnType>

工作线程执行过程：
for(;;) {
  {
    lock(taskQueMtx_)
    
    while (taskQue_.empty()) {
      if (!isPoolRunning_) {
        threads_.erase(threadid)  // 移除自己
        exitCond_.notify_all()    // 通知等待者
        return;  // 退出线程
      }
      
      if (MODE_CACHED) {
        if (wait_timeout(1s)) {
          if (idle_time > 60s) {
            threads_.erase(threadid)
            --curThreadSize_
            return;  // 退出线程
          }
        }
      } else {  // MODE_FIXED
        notEmpty_.wait(lock)  // 阻塞等待任务
      }
    }
    
    task = taskQue_.front()
    taskQue_.pop()
    --taskSize_
    notFull_.notify_all()  // 通知提交线程可以继续提交
  }  // 释放锁
  
  task()  // 执行任务（不持有锁）
}
```

**状态详解：**

| 状态 | 含义 | 操作 |
|------|------|------|
| **Idle (空闲)** | 无任务执行 | 等待任务或退出信号 |
| **Executing (执行中)** | 正在执行任务 | 不持有taskQueMtx_ |
| **Waiting (等待中)** | 等待任务到来 | 在condition_variable上阻塞 |
| **Exiting (退出中)** | 检测到退出信号 | 清理资源，返回线程函数 |

#### 3. 销毁阶段 (线程池析构/关闭)

```
~ThreadPool() {
  isPoolRunning_ = false;
  
  {
    lock(taskQueMtx_)
    notEmpty_.notify_all()  // 唤醒所有等待的线程
    
    // 等待所有线程退出
    exitCond_.wait(lock, [&]() {
      return threads_.size() == 0;  // 所有线程已移除自己
    });
  }  // 自动解锁
  
  // 此时所有线程都已退出，map被清空
  // 智能指针自动释放所有Thread对象
}
```

**销毁流程：**
```
1. 设置 isPoolRunning_ = false
   └─ 通知所有线程不要继续等待

2. notEmpty_.notify_all()
   └─ 唤醒所有在condition_variable上阻塞的线程

3. 每个工作线程醒来后：
   ├─ 检查 if (!isPoolRunning_)
   ├─ threads_.erase(threadid)  // 自己从map中删除
   ├─ exitCond_.notify_all()    // 通知等待者
   └─ return  // 线程函数结束

4. 主线程在exitCond_.wait()上阻塞：
   ├─ 等到 threads_.size() == 0
   │  (即所有线程都已从map中删除)
   └─ 继续执行，析构函数结束

5. 所有对象自动释放：
   ├─ threads_ (map) 销毁
   ├─ taskQue_ (queue) 销毁
   ├─ 所有Thread对象被delete
   └─ 互斥锁和条件变量自动释放
```

### FIXED vs CACHED 模式下的线程生命周期

#### FIXED 模式
```
创建时                   运行期                   销毁时
│                       │                       │
thread1 ─────────────────────────────────────── (exit)
│                       ▲
│              taskQue: [task1, task2, ...]
│                       │
thread2 ─────────────────────────────────────── (exit)
│                       │
│                    等待/执行
│                    阻塞在notEmpty_
│
thread4 ──────────────────────────────────────── (exit)

特点：
- 线程数固定不变
- 都在notEmpty_条件变量上等待
- 无需检查空闲时间
- 直到线程池销毁才退出
```

#### CACHED 模式
```
创建时  submit1-3  submit4-5  idle>60s  销毁时
│       │         │         │         │
T1 ─────┼─────────┼────exec─┤(delete)-┤
        │         │         │         │
T2 ─────┼─────────┼────exec─┤(delete)-┤
        │         │         │         │
        T3 ──────┼────exec──┤(delete)-┤
                 │         │         │
                T4 ──exec───┤(delete)-┤
                            │
                           T5 (auto_delete on timeout)

特点：
- 根据任务负载动态创建线程
- 超过60秒空闲的线程自动删除
- 最多创建threadSizeThreshHold个线程
- 优化资源利用率
```

### 关键同步点

| 条件变量 | 作用 | 谁在等待 | 谁在通知 |
|---------|------|---------|---------|
| **notEmpty_** | 任务队列非空 | 工作线程 (等待任务) | 提交线程 (提交任务后) |
| **notFull_** | 任务队列未满 | 提交线程 (队列满时) | 工作线程 (取出任务后) |
| **exitCond_** | 所有线程已退出 | 主线程 (析构时) | 工作线程 (退出时) |

### 死锁风险分析

**常见死锁场景：**

```cpp
// ❌ 危险：在持有notFull_锁时等待notEmpty_
{
  lock(taskQueMtx_)
  notFull_.wait(lock)  // 等待队列有空间
  // 如果在这里其他线程需要notFull_就会死锁
}

// ❌ 危险：线程析构时仍持有锁
~Thread() {  // 分离线程中
  // 如果主线程此时在获得锁，会导致死锁
}

// ✅ 正确：及时释放锁
{
  lock(taskQueMtx_)
  task = taskQue_.pop()
}  // 锁自动释放
task()  // 在无锁的情况下执行任务
```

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
