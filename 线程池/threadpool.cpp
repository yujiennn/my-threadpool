#include"threadpool.h"
#include<iostream>
#include<functional>
#include<thread>
#include<chrono>
const int TASK_MAX_THRESHOLD = 2; //线程数量上限
const int THREAD_MAX_THRESHOLD = 100; //任务队列上限   
const int THREAD_MAX_IDLE_TIME = 60; //线程最大空闲时间 60s
ThreadPool::ThreadPool() :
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
//线程池析构
ThreadPool::~ThreadPool()
{
	isPoolRunning_ = false;
    
    //等待线程池里面所有的线程返回
	//有两种状态：阻塞&正在执行任务
	std::unique_lock<std::mutex> lock(taskQueMtx_);
    notEmpty_.notify_all();
    exitCond_.wait(lock, [&]()->bool {return threads_.size() == 0; });

}

void ThreadPool::setMode(PoolMode mode)
{
    
    poolMode_ = mode;
}

void ThreadPool::setTaskQueMaxThreshold(int threshhold)
{
    taskQueMaxThreshHold_ = threshhold;
}

Result ThreadPool::submitTask(std::shared_ptr<Task> sp)
{
    //获取锁
	std::unique_lock<std::mutex> lock(taskQueMtx_);
    //线程的通信 等待任务队列有空余
	//用户提交任务不能阻塞超过一秒，否则返回失败 wait wait_for wait_until  wait_until可以指定一个绝对时间点，wait_for可以指定一个相对时间点，wait则是一直等待直到条件满足
    if (!notFull_.wait_for(lock, std::chrono::seconds(1), [&]()->bool {return taskQue_.size() < taskQueMaxThreshHold_; }))
    {
		//提交任务失败，返回
		std::cerr << "task queue is full, submit task fail!" << std::endl;
        return Result(sp,false);
    }
    //如果有空余，把任务放入任务队列中
	taskQue_.emplace(sp);
	++taskSize_;
    //因为新放了任务，在notEmpty上通知
	notEmpty_.notify_all();
	//cached模式 任务处理比较紧急 场景：小而快的任务，需要根据任务数量和空闲线程数量来动态调整线程池中线程的数量，来满足任务的处理需求
    if (poolMode_ == PoolMode::MODE_CACHED
        &&taskSize_>idleThreadSize_
        &&curThreadSize_<threadSizeThreshHold_)
    {
		std::cout << "create new thread..." << std::endl;
        //创建新线程
        auto ptr = std::make_unique<Thread>(std::bind(&ThreadPool::threadFunc, this,std::placeholders::_1));
        int threadId = ptr->getId();
        threads_.emplace(threadId, std::move(ptr));
        //启动线程
		threads_[threadId]->start();
		//修改线程个数相关变量的值
        ++curThreadSize_;
		idleThreadSize_++;
    }
    //返回任务的Result对象
	return Result(sp);
}


void ThreadPool::setThreadSizeThreshHold(int threshhold)
{   
    if (checkRunningState())
    {
        return;
    }
    if(poolMode_==PoolMode::MODE_CACHED)
    {
        threadSizeThreshHold_ = threshhold;
    }

}

//启动线程池
void ThreadPool::start(size_t initThreadSize)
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
        auto ptr = std::make_unique<Thread>(std::bind(&ThreadPool::threadFunc, this,std::placeholders::_1));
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
}
//定义线程函数
void ThreadPool::threadFunc(int threadid)
{
	auto lastTime = std::chrono::high_resolution_clock().now();//获取当前时间点，记录上一次线程执行任务的时间点
	//所有任务必须要执行完才能结束线程池，所以线程函数的循环条件是线程池在运行
    for(;;)
    {
		std::shared_ptr<Task> task;
        {
            std::unique_lock<std::mutex> lock(taskQueMtx_);
            //等待notEmpty条件满足，等待任务队列有任务可取
            std::cout << "thread id: " << std::this_thread::get_id() << " 尝试获取任务..." << std::endl;

            //cached模式下，有可能已经创建了很多线程，但是空闲时间超过60s，应该把多余的线程结束回收掉
            //当前时间-上一次线程直线的时间>60s
            
            
                //每一秒返回一次  怎么区分：超时返回？还是有任务带执行返回
                //锁+加双重判断
                while (taskQue_.size()==0)
                {
                    if (isPoolRunning_)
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
                    else{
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
            task->exec();
        } //调用任务的run方法来执行任务

        idleThreadSize_++;
        lastTime = std::chrono::high_resolution_clock().now();//更新上一次线程执行任务的时间点
    }
   
}

bool ThreadPool::checkRunningState() const
{
    return isPoolRunning_;
}

/////////////////////线程方法实现
int Thread::generateId_ = 0;

void Thread::start()
{
    //创建一个线程来执行一个线程函数
	std::thread t(func, threadId_);//线程id和线程函数绑定在一起，线程函数需要知道线程id来执行任务
    t.detach(); //分离线程
}

Thread::Thread(ThreadFunc func) :
    func(func)
	, threadId_(generateId_++)
{
}

Thread::~Thread()
{
}
int Thread::getId() const
{
    return threadId_;
}
Task::Task()
    :result_(nullptr)
{

}
/////////////////////////////////////Task方法实现
void Task::exec()
{
    if (result_ != nullptr)
    {
        result_->setVal(run());
    }
}

void Task::setResult(Result* res)
{
	result_ = res;
}


///////////////////////////////      result方法实现
Result::Result(std::shared_ptr<Task> task, bool isValid) :
    isValid_(isValid),
	task_(task)
{
	task->setResult(this);//把result对象传给task对象，让task对象在执行完任务后，能够把结果存储到result对象中去
}

void Result::setVal(Any any)
{
    //存储task的返回值
    this->any_ = std::move(any);
	sem_.post();//已经获取的任务的返回值，增加信号量，唤醒用户线程来获取返回值
}

Any Result::get()
{
    if (!isValid_)
    {
        return "";
    }
	sem_.wait();//task任务如果没有执行完，这里会阻塞用户的线程
    return std::move(any_);

}