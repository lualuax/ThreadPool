#include "ThreadPool.h"
#include <iostream>
ThreadPool::ThreadPool(int min, int max) : m_maxThread(max), m_minThread(min), 
m_stop(false), m_idleThread(max), m_curThread(max)
{
	//创建管理者线程
	m_manager = new thread(&ThreadPool::manager, this);
	//工作线程
	for (int i = 0; i < max; i++)
	{
		thread t(&ThreadPool::work, this);
		m_workers.insert(make_pair(t.get_id(), move(t)));
	}
}

ThreadPool::~ThreadPool()
{
	m_stop = true;

	m_condition.notify_all();
	for (auto& it : m_workers)
	{
		thread& t = it.second;
		if (t.joinable())
		{
			cout << "······线程" << t.get_id() << "将要退出了" << endl;
			t.join();
		}
	}
	if (m_manager->joinable())
	{
		m_manager->join();
	}
	delete m_manager;
}

void ThreadPool::addTask(function<void(void)> task)
{
	{
		lock_guard<mutex> locker(m_queueMutex);
		m_tasks.emplace(task);
	}
	m_condition.notify_one();
}

void ThreadPool::manager()
{
	while (!m_stop.load())
	{
		this_thread::sleep_for(chrono::seconds(1));
		int idel = m_idleThread.load();
		int cur = m_curThread.load();
		if (idel > cur / 2 && cur > m_minThread)
		{
			//每次销毁2个线程
			m_exitThread.store(2);
			m_condition.notify_all();
			for (auto id : m_ids)
			{
				auto it = m_workers.find(id);
				if (it != m_workers.end())
				{
					cout << "============线程 " << (*it).first << "被销毁了···" << endl;
					(*it).second.join();
					m_workers.erase(it);
				}
			}
			m_ids.clear();
		}
		else if (idel == 0 && cur < m_maxThread)
		{
			thread t(&ThreadPool::m_workers, this);
			m_workers.insert(make_pair(t.get_id(), move(t)));
			m_curThread++;
			m_idleThread++;
		}
	}
}

void ThreadPool::work()
{
	while (!m_stop.load())
	{
		function<void(void)> task = nullptr;
		{
			unique_lock<mutex> locker(m_queueMutex);
			while (m_tasks.empty() && !m_stop)
			{
				m_condition.wait(locker);
				if (m_exitThread.load() > 0)
				{
					m_curThread--; 
					m_exitThread--;
					cout << "---------线程退出了;Thread" << this_thread::get_id() << endl;
					lock_guard<mutex> lck(m_idsMutex);
					m_ids.emplace_back(this_thread::get_id());
					return;
				}
			}
			if (!m_tasks.empty())
			{
				cout << "---------取出了任务：Thread" << this_thread::get_id() << endl;
				task = move(m_tasks.front());
				m_tasks.pop();
			}
		}
		if (task)
		{
			m_idleThread--;
			task();
			m_idleThread++;
		}
	 }

}

void calc(int x, int y)
{
	int z = x + y;
	cout << "z = " << z << endl;
	this_thread::sleep_for(chrono::seconds(2));
}

int calc1(int x, int y)
{
	int z = x + y;
	this_thread::sleep_for(chrono::seconds(2));
	return z;
}

class Test: public enable_shared_from_this<Test>
{
public:
	Test()
	{
		cout << "construct Test..." << endl;
	}
	Test(int x) : m_num(x)
	{
		cout << "construct Test, x = " << x << endl;
	}
	Test(string str)
	{
		cout << "construct Test, str = " << str << endl;
	}
	shared_ptr<Test> getSharedPtr()//wrong
	{
		return shared_ptr<Test>(this);
	}
	shared_ptr<Test> getSharedPtr1()//yes
	{
		return shared_from_this();
	}
	~Test()
	{
		cout << "destruct Test..." << endl;
	}
	void setValue(int v)
	{
		m_num = v;
	}
	void print()
	{
		cout << "m_num: " << m_num << endl;
	}
	int m_num;
};

template <typename T>
shared_ptr<T> make_share_array(size_t size)
{
	return shared_ptr<T>(new T[size], default_delete<T[]>());
}

int main()
{
#ifdef _Release
	//线程池
	ThreadPool pool;
	vector<future<int>> results;
	for (int i = 0; i < 10; i++)
	{
		results.emplace_back(pool.addTask(calc1, i, i * 2));
	}
	for (auto& item : results)
	{
		cout << "线程执行的结果： " << item.get() << endl;
	}
	getchar();
#endif

#ifdef _Release
	//共享指针
	// 注意：
	//		1. 不能使用同一个原始地址初始化多个共享智能指针
	Test* t = new Test;
	shared_ptr<Test*> pt1(t);
	shared_ptr<Test*> pt2(t);//error 会析构2次
	shared_ptr<Test*> pt2 = ptr1;//ok 只会析构1次
	//		2. 函数不能返回管理了this的共享智能指针对象
	shared_ptr<Test> sp1(new Test);
	shared_ptr<Test> sp2 = sp1->getSharedPtr();//error 与sp1同一地址，析构2次
	shared_ptr<Test> sp3 = sp1->getSharedPtr1();//ok  继承C++提供的this指针模板，析构1次
	//		3. 共享智能指针不能循环引用
	//通过构造函数初始化
	shared_ptr<int> ptr1(new int(3));
	cout << "ptr1 use_count:" << ptr1.use_count() << endl;
	//通过移动构造和拷贝构造函数初始化
	shared_ptr<int> ptr2 = move(ptr1);
	cout << "ptr1 use_count:" << ptr1.use_count() << endl;
	cout << "ptr2 use_count:" << ptr2.use_count() << endl;
	shared_ptr<int> ptr3 = ptr2;
	cout << "ptr3 use_count:" << ptr3.use_count() << endl;
	cout << "ptr2 use_count:" << ptr2.use_count() << endl;
	//通过make_shared初始化
	shared_ptr<int> ptr4 = make_shared<int>(8);
	shared_ptr<Test> ptr5 = make_shared<Test>(8);
	shared_ptr<Test> ptr6 = make_shared<Test>("sos");
	//通过reset初始化
	ptr6.reset();
	cout << "ptr6 use_count:" << ptr6.use_count() << endl;

	ptr5.reset(new Test("uuuuu"));
	cout << "ptr5 use_count:" << ptr5.use_count() << endl;
	//获取原始指针
	Test* t = ptr5.get();
	t->setValue(5);
	t->print();

	ptr5->setValue(100);
	ptr5->print();
	//指定删除器
	shared_ptr<Test> ppp(new Test(100), [](Test* t) {
		//释放内存 
		cout << "----------" << endl;
		delete t;
	});
	//指定删除器（数组）
	shared_ptr<Test> p1(new Test[5], [](Test* t) {
		//释放内存 数组类型地址
		cout << "----------" << endl;
		delete[] t;
	});
	//C++默认删除器
	shared_ptr<Test> p2(new Test[5], default_delete<Test[]>());
	//封装自动调用删除器函数
	shared_ptr<Test> p3 = make_share_array<Test>(5);
#endif

#ifdef _Release
	//独占指针 unique_ptr
	//通过构造函数初始化
	unique_ptr<int> ptr1(new int(9));
	//通过移动构造函数初始化
	unique_ptr<int> ptr2 = move(ptr1);
	//通过reset初始化
	ptr2.reset(new int(8));
	//获取原始指针
	unique_ptr<Test> ptr3(new Test(1));
	Test* pt = ptr3.get();
	pt->setValue(2);
	pt->print();
	ptr3->setValue(6);
	ptr3->print();
	//删除器 lamda不需要捕获参数时作为函数指针
	using ptrFunc = void(*)(Test*);
	unique_ptr<Test, ptrFunc> ptr4(new Test("hello"), [](Test* t) {
		cout << "----删除------" << endl;
		delete t;
	});
	//lamda需要捕获参数时作为仿函数，要用function包装
	unique_ptr<Test, function<void(Test*)>> ptr5(new Test("hello"), [=](Test* t) {
		cout << "----删除------" << endl;
		delete t;
	});
	//独占的智能指针可以管理数组类型的地址，能够自动释放
	unique_ptr<Test[]> ptr6(new Test[3]);
	//c++11 shared_ptr不支持，后续优化可以使用了
	shared_ptr<Test[]> ptr7(new Test[3]);
#endif

	//weak_ptr
#ifdef _Release

#endif
	return 0;
} 

