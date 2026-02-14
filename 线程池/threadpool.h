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
class Any
{
public:
	Any() = default; //默认构造函数
	~Any() = default; //默认析构函数
	Any(const Any&) = delete; //禁止拷贝构造函数，防止对象被复制
	Any& operator=(const Any&) = delete; //禁止赋值操作符，防止对象被复制
	Any(Any&&) = default; //默认移动构造函数，允许对象被移动
	Any& operator=(Any&&) = default; //默认移动赋值操作符，允许对象被移动
	template<typename T>
    Any(T data) :base_(std::make_unique<Derive<T>>(data)){}//构造函数，接受任意类型的值并存储
	template<typename T>
    T cast_()
    {
        //我们怎么从base_找到他所指向的对象
        Derive<T>* pd = dynamic_cast<Derive<T>*>(base_.get()); //尝试将基类指针转换为派生类指针
        if (pd == nullptr)
        {
			throw "type is unmatched!"; //如果转换失败，抛出异常
        }
		return pd->getData(); //如果转换成功，返回存储的值
    }
private:
    class Base {
    public:
		virtual ~Base() = default; //虚析构函数，确保派生类对象能够正确销毁
    };
    //派生类类型
	template<typename T>
    class Derive : public Base {
    public:
        Derive(T data) : data_(data) {} //构造函数，接受任意类型的值并存储
        T getData() { return data_; } //获取存储的值
    private:
        T data_; //存储任意类型的值
    };
private:
	std::unique_ptr<Base> base_; //指向基类的智能指针，用于存储派生类对象，实现类型擦除
};

//实现一个信号量类
class Semaphore
{
public:
    Semaphore(int limit=0):resLimit_()
    {}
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
//Task类型的前置声明
class Task;
//实现接收提交到线程池的task任务执行完成后的返回值Result
class Result
{
public:
    Result(std::shared_ptr<Task> task, bool isValid=true);
	~Result() = default; //默认析构函数
    //问题一：setval方法，获取任务执行完的返回值
	void setVal(Any any);
    //问题二：get方法，用户调用这个方法获取task的返回值
    Any get();
private:
	Any any_; //存储任意类型的值，表示任务执行完成后的返回结果
	Semaphore sem_; //信号量，用于等待任务执行完成的通知
	std::shared_ptr<Task> task_; //存储提交的任务对象，方便在任务执行完成后获取结果
    std::atomic<bool> isValid_;//返回值是否有效
};


class Task
{
public:
    Task();
	~Task() = default; //默认析构函数
    void exec();
    void setResult(Result* res);
    virtual Any run() = 0; //纯虚函数，子类必须实现

private:
    Result* result_;
};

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
    void start(); //启动线程
    //线程构造
    Thread(ThreadFunc func);
    //线程析构
    ~Thread();

    //获取线程ID
    int getId() const; //返回线程ID
private:
    ThreadFunc func; //线程函数
    static int generateId_;
	int threadId_; //线程ID
};


//线程池类型
class ThreadPool
{
public:
    ThreadPool();
    ~ThreadPool();
    //设置线程池模式
    void setMode(PoolMode mode);
    void setTaskQueMaxThreshold(int threshhold);
    //向线程池提交任务
    Result submitTask(std::shared_ptr<Task> sp);

    //设置线程池cached模式下线程阈值
	void setThreadSizeThreshHold(int threshhold);

    void start(size_t initThreadSize = std::thread::hardware_concurrency()); //启动线程池

    ThreadPool(const ThreadPool&) = delete; //禁止拷贝构造
    ThreadPool& operator=(const ThreadPool&) = delete; //禁止赋值操作
private:
    //定义线程函数
    void threadFunc(int threadid);
    //检查pool的运行状态
	bool checkRunningState() const;
private:
	std::unordered_map<int, std::unique_ptr<Thread>> threads_; //线程池中的线程映射，key为线程ID，value为线程对象的智能指针

    size_t initThreadSize_; //初始线程数
	std::atomic_int curThreadSize_; //当前线程数，初始值为0，表示没有线程

	int threadSizeThreshHold_; //线程数量阈值，超过该值时考虑增加线程
    std::queue<std::shared_ptr<Task>> taskQue_; //任务队列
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