#include "threadpool.h"
#include<chrono>
#include<thread>
#include<iostream>
using uLong = unsigned long;
class MyTask : public Task
{
	public:
		MyTask(int begin,int end)
			:begin_(begin), end_(end)
		{}
	Any run() override
	{
		std::cout << "thread id: " << std::this_thread::get_id() << " begin" << std::endl;
		std::this_thread::sleep_for(std::chrono::seconds(1)); //模拟任务执行时间，睡眠1秒
		
		uLong sum = 0;
		for (int i = begin_; i <= end_; ++i)
		{
			sum += i;
		}
		std::cout << "thread id: " << std::this_thread::get_id() << " end" << std::endl;
		return sum; //返回计算结果，类型为Any，可以存储任意类型的值

	}
private:
	int begin_;
	int end_;
};

int main()
{
	{
		ThreadPool pool;
		pool.setMode(PoolMode::MODE_CACHED);
		pool.start(2); //启动线程池，初始线程数为2
		Result res1 = pool.submitTask(std::make_shared<MyTask>(1, 1000000000)); //提交一个任务，计算1到100的和
		Result res2 = pool.submitTask(std::make_shared<MyTask>(1000000001, 2000000000)); //提交一个任务，计算1到100的和
		pool.submitTask(std::make_shared<MyTask>(200000001, 300000000));
		pool.submitTask(std::make_shared<MyTask>(200000001, 300000000));
		pool.submitTask(std::make_shared<MyTask>(200000001, 300000000));

		uLong sum1 = res1.get().cast_<uLong>();
		std::cout << sum1 << std::endl;
	}

	std::cout << "main over!"<<std::endl;
	getchar(); //等待用户输入，防止程序过早退出，观察线程池的执行情况

#if 0
	{
		ThreadPool pool;
		pool.setMode(PoolMode::MODE_CACHED);
		//开始启动线程池
		pool.start(4);
		Result res1 = pool.submitTask(std::make_shared<MyTask>(1, 100000000)); //提交一个任务，计算1到100的和
		Result res2 = pool.submitTask(std::make_shared<MyTask>(100000001, 200000000)); //提交一个任务，计算1到100的和
		Result res3 = pool.submitTask(std::make_shared<MyTask>(200000001, 300000000)); //提交一个任务，计算1到100的和
		pool.submitTask(std::make_shared<MyTask>(200000001, 300000000));
		pool.submitTask(std::make_shared<MyTask>(200000001, 300000000));
		pool.submitTask(std::make_shared<MyTask>(200000001, 300000000));
		uLong sum1 = res1.get().cast_<uLong>();
		uLong sum2 = res2.get().cast_<uLong>();
		uLong sum3 = res3.get().cast_<uLong>();
		std::cout << (sum1 + sum2 + sum3) << std::endl;
		//pool.submitTask(std::make_shared<MyTask>());
		//pool.submitTask(std::make_shared<MyTask>());
		//pool.submitTask(std::make_shared<MyTask>());
		//pool.submitTask(std::make_shared<MyTask>());
		//pool.submitTask(std::make_shared<MyTask>());
		//pool.submitTask(std::make_shared<MyTask>());
		//pool.submitTask(std::make_shared<MyTask>());
		//pool.submitTask(std::make_shared<MyTask>());
		//pool.submitTask(std::make_shared<MyTask>());
	}
	getchar(); //等待用户输入，防止程序过早退出，观察线程池的执行情况
#endif
	return 0;
}
