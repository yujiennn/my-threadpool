#ifndef THREADPOOL_H
#define THREADPOOL_H
#include<vector>
#include<queue>
#include<memory>
#include<atomic>
#include<mutex>
#include<functional>
#include<condition_variable>
#include<unordered_map>
#include<thread>
#include<future>
#include<iostream>
#include<chrono>
const int TASK_MAX_THRESHOLD = 2; //线程数量上限
const int THREAD_MAX_THRESHOLD = 100; //任务队列上限   
const int THREAD_MAX_IDLE_TIME = 60; //线程最大空闲时间 60s
/*
example:
ThreadPool pool;
pool.start(6); //启动线程池，初始线程数为6
class MyTask : public Task
{
public:
    void run() override
    {
        //任务具体执行的代码
    }
};
pool.submitTask(std::make_shared<MyTask>()); //向线程池提交任务 MyTask是用户自定义的任务类型，继承自Task并重写run方法

*/
//任务抽象基类
//用户可以自定义任务类型，继承该类并重写run方法
//Any类型：可以接收任意数据的类型

//实现一个信号量类
class Semaphore
{
public:
    Semaphore(int limit = 0) :resLimit_()
    {
    }
    ~Semaphore() = default; //默认析构函数
    void wait()
    {
        std::unique_lock<std::mutex> lock(mtx_); //获取互斥锁，保护资源数量的访问
        cond_.wait(lock, [&]() {return resLimit_ > 0; }); //等待条件变量，直到资源数量大于0
        resLimit_--; //资源数量减1，表示占用一个资源
    }


    //增加一个信号量资源
    void post()
    {
        std::unique_lock<std::mutex> lock(mtx_); //获取互斥锁，保护资源数量的访问
        ++resLimit_; //增加资源数量
        cond_.notify_all(); //通知一个等待的线程，资源已增加
    }
private:
    int resLimit_; //资源数量
    std::mutex mtx_; //互斥锁，保护资源数量的访问
    std::condition_variable cond_; //条件变量，用于线程等待和通知

};
//实现接收提交到线程池的task任务执行完成后的返回值Result



enum class PoolMode
{
    MODE_FIXED,     //固定线程数
    MODE_CACHED     //动态线程数
};

//线程类型
class Thread
{
public:
    using ThreadFunc = std::function<void(int)>; //线程函数类型定义
    void start()
    {
        //创建一个线程来执行一个线程函数
        std::thread t(func, threadId_);//线程id和线程函数绑定在一起，线程函数需要知道线程id来执行任务
        t.detach(); //分离线程
    }//启动线程
    //线程构造
    Thread(ThreadFunc func) :
        func(func)
        , threadId_(generateId_++)
    {
    }
    //线程析构
	~Thread() = default;

    //获取线程ID
    int getId() const 
    {
        return threadId_;
    }//返回线程ID
private:
    ThreadFunc func; //线程函数
    static int generateId_;
    int threadId_; //线程ID
};
int Thread::generateId_ = 0;

//线程池类型
class ThreadPool
{
public:
    ThreadPool() :
        initThreadSize_(0),
        taskSize_(0),
        taskQueMaxThreshHold_(TASK_MAX_THRESHOLD),
        poolMode_(PoolMode::MODE_FIXED),
        curThreadSize_(0),
        threadSizeThreshHold_(THREAD_MAX_THRESHOLD),
        isPoolRunning_(false),
        idleThreadSize_(0)
    {
    }
    ~ThreadPool()
    {
        isPoolRunning_ = false;

        //等待线程池里面所有的线程返回
        //有两种状态：阻塞&正在执行任务
        std::unique_lock<std::mutex> lock(taskQueMtx_);
        notEmpty_.notify_all();
        exitCond_.wait(lock, [&]()->bool {return threads_.size() == 0; });

    }
    //设置线程池模式
    void setMode(PoolMode mode)
    {
        if (checkRunningState())
            return;
       
        poolMode_ = mode;
    }
    void setTaskQueMaxThreshold(int threshhold)
    {
        taskQueMaxThreshHold_ = threshhold;
    }
    //向线程池提交任务
    //使用可变惨模版编程，让submitTask可以接收任意任务函数和任意数量的参数
    //Result submitTask(std::shared_ptr<Task> sp);
	template<typename Func, typename... Args>
	auto submitTask(Func&& func, Args&&... args) -> std::future<decltype(func(args...))>
    {
        //打包任务，放到任务队列里面
		using RType = decltype(func(args...));
        auto task=std::make_shared<std::packaged_task<RType()>>(
            std::bind(std::forward<Func>(func), std::forward<Args>(args)...)
        );
        std::future<RType> result= task->get_future();
        //获取锁
        std::unique_lock<std::mutex> lock(taskQueMtx_);
        //线程的通信 等待任务队列有空余
        //用户提交任务不能阻塞超过一秒，否则返回失败 wait wait_for wait_until  wait_until可以指定一个绝对时间点，wait_for可以指定一个相对时间点，wait则是一直等待直到条件满足
        if (!notFull_.wait_for(lock, std::chrono::seconds(1), [&]()->bool {return taskQue_.size() < taskQueMaxThreshHold_; }))
        {
            //提交任务失败，返回
            std::cerr << "task queue is full, submit task fail!" << std::endl;
            auto task = std::make_shared<std::packaged_task<RType()>>(
                []() -> RType {
                    return RType();
				}
            );
			(*task)();
            return task->get_future();
        }
        //如果有空余，把任务放入任务队列中
        //taskQue_.emplace(sp);
		taskQue_.emplace([task]() { (*task)(); });
        ++taskSize_;
        //因为新放了任务，在notEmpty上通知
        notEmpty_.notify_all();
        //cached模式 任务处理比较紧急 场景：小而快的任务，需要根据任务数量和空闲线程数量来动态调整线程池中线程的数量，来满足任务的处理需求
        if (poolMode_ == PoolMode::MODE_CACHED
            && taskSize_ > idleThreadSize_
            && curThreadSize_ < threadSizeThreshHold_)
        {
            std::cout << "create new thread..." << std::endl;
            //创建新线程
            auto ptr = std::make_unique<Thread>(std::bind(&ThreadPool::threadFunc, this, std::placeholders::_1));
            int threadId = ptr->getId();
            threads_.emplace(threadId, std::move(ptr));
            //启动线程
            threads_[threadId]->start();
            //修改线程个数相关变量的值
            ++curThreadSize_;
            idleThreadSize_++;
        }
        //返回任务的Result对象
        return result;

    }
    //设置线程池cached模式下线程阈值
    void setThreadSizeThreshHold(int threshhold)
    {
        if (checkRunningState())
        {
            return;
        }
        if (poolMode_ == PoolMode::MODE_CACHED)
        {
            threadSizeThreshHold_ = threshhold;
        }

    }

    void start(size_t initThreadSize = std::thread::hardware_concurrency())
    {
        //设计线程池的运行状态
        isPoolRunning_ = true;
        //记录初始线程个数
        initThreadSize_ = initThreadSize;
        curThreadSize_ = initThreadSize;
        //创建线程对象
        for (int i = 0; i < initThreadSize_; ++i)
        {
            //创建线程对象的时候，把线程函数给到thread线程函数
            auto ptr = std::make_unique<Thread>(std::bind(&ThreadPool::threadFunc, this, std::placeholders::_1));
            int threadId = ptr->getId();
            threads_.emplace(threadId, std::move(ptr));
            // threads_.emplace_back(std::move(ptr));
        }
        //启动所有线程
        for (int i = 0; i < initThreadSize_; ++i)
        {
            threads_[i]->start();
            idleThreadSize_++;
        }
    }//启动线程池

    ThreadPool(const ThreadPool&) = delete; //禁止拷贝构造
    ThreadPool& operator=(const ThreadPool&) = delete; //禁止赋值操作
private:
    //定义线程函数
    void threadFunc(int threadid)
    {
        auto lastTime = std::chrono::high_resolution_clock().now();//获取当前时间点，记录上一次线程执行任务的时间点
        //所有任务必须要执行完才能结束线程池，所以线程函数的循环条件是线程池在运行
        for (;;)
        {
            Task task;
            {
                std::unique_lock<std::mutex> lock(taskQueMtx_);
                //等待notEmpty条件满足，等待任务队列有任务可取
                std::cout << "thread id: " << std::this_thread::get_id() << " 尝试获取任务..." << std::endl;

                //cached模式下，有可能已经创建了很多线程，但是空闲时间超过60s，应该把多余的线程结束回收掉
                //当前时间-上一次线程直线的时间>60s


                    //每一秒返回一次  怎么区分：超时返回？还是有任务带执行返回
                    //锁+加双重判断
                while (taskQue_.size() == 0)
                {
                    if (!isPoolRunning_)
                    {
                        //线程池要结束回收资源
                        threads_.erase(threadid);
                        std::cout << "thread id: " << std::this_thread::get_id() << " exit!" << std::endl;
                        exitCond_.notify_all();
                        return;
                    }


                    if (poolMode_ == PoolMode::MODE_CACHED)
                    {
                        //条件变量超时返回了
                        if (std::cv_status::timeout == notEmpty_.wait_for(lock, std::chrono::seconds(1)))
                        {
                            auto now = std::chrono::high_resolution_clock().now();
                            auto dur = std::chrono::duration_cast<std::chrono::seconds>(now - lastTime);
                            if (dur.count() >= THREAD_MAX_IDLE_TIME)
                            {
                                //回收当前线程
                                 //记录线程数量相关变量的值修改
                                 //把线程对象从线程列表容器中删除   
                                 //threadid->thread对象-》删除
                                threads_.erase(threadid);
                                curThreadSize_--;
                                idleThreadSize_--;
                                std::cout << "thread id: " << std::this_thread::get_id() << " exit!" << std::endl;
                                return;
                            }
                        }
                    }
                    else {
                        notEmpty_.wait(lock);
                    }
                    //              if (!isPoolRunning_)
                    //              {
                    //                  threads_.erase(threadid);
                    //                  std::cout << "thread id: " << std::this_thread::get_id() << " exit!" << std::endl;
                                      //exitCond_.notify_all();
                    //                  return;
                    //              }
                }
                //线程池要结束，回收线程资源



                idleThreadSize_--;
                //取一个任务出来，执行任务
                std::cout << "thread id: " << std::this_thread::get_id() << " 获取任务成功" << std::endl;
                task = taskQue_.front();
                taskQue_.pop();
                --taskSize_;
                if (taskQue_.size() > 0)
                {
                    //如果任务队列中还有任务，继续在notEmpty上通知
                    notEmpty_.notify_all();

                }

                //因为取了一个任务出来，在notFull上通知
                notFull_.notify_all();

            }
            //获取锁
            if (task != nullptr)
            {
                //task->run();
               // task->exec();
                task();
            } //调用任务的run方法来执行任务

            idleThreadSize_++;
            lastTime = std::chrono::high_resolution_clock().now();//更新上一次线程执行任务的时间点
        }

    }
    //检查pool的运行状态
    bool checkRunningState() const
    {
        return isPoolRunning_;
    }
private:
    std::unordered_map<int, std::unique_ptr<Thread>> threads_; //线程池中的线程映射，key为线程ID，value为线程对象的智能指针

    size_t initThreadSize_; //初始线程数
    std::atomic_int curThreadSize_; //当前线程数，初始值为0，表示没有线程

    int threadSizeThreshHold_; //线程数量阈值，超过该值时考虑增加线程

    //Task任务->函数对象
	using Task = std::function<void()>; //任务类型定义，使用std::function来表示一个可调用对象，参数列表为空，返回类型为void
    std::queue<Task> taskQue_; //任务队列
    std::atomic<int> taskSize_; //任务数量
    int taskQueMaxThreshHold_; //任务数量阈值，超过该值时考虑增加线程
    std::mutex taskQueMtx_; //保护任务队列的互斥锁
    std::condition_variable notEmpty_; //任务队列非空的条件变量
    std::condition_variable notFull_; //任务队列未满的条件变量
    std::condition_variable exitCond_; //线程退出的条件变量

    PoolMode poolMode_; //线程池模式

    //表示当前线程池的启动状态
    std::atomic_bool isPoolRunning_;
    std::atomic_int idleThreadSize_; //空闲线程数量，初始值为0，表示没有空闲线程

};

#endif
