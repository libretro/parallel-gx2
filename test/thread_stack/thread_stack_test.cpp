// The stacks of the Switch's threads (src/Common/switch/thread_stack.c), on
// Linux, linked as the Switch 2's core is: a std::thread and what is under
// std::async get the 2 MB rather than the system's own, run what they were
// given, free it, and join; pthread_create does the same, and keeps to what
// a caller asks for. C++ as std::thread is what it is about.
#include <atomic>
#include <cstdio>
#include <future>
#include <memory>
#include <thread>

#include <pthread.h>

static int s_failures;
#define CHECK(c) do { if (!(c)) { std::fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #c); s_failures++; } } while (0)

static size_t StackSize()
{
	pthread_attr_t attr;
	void* at;
	size_t size = 0;
	pthread_getattr_np(pthread_self(), &attr);
	pthread_attr_getstack(&attr, &at, &size);
	pthread_attr_destroy(&attr);
	return size;
}

static void* StackSizeOf(void* out)
{
	*(size_t*)out = StackSize();
	return nullptr;
}

int main()
{
	pthread_t p;
	size_t got = 0;
	// first: glibc hands an ended thread's larger stack on
	pthread_attr_t attr;
	pthread_attr_init(&attr);
	pthread_attr_setstacksize(&attr, 512 * 1024);
	CHECK(pthread_create(&p, &attr, StackSizeOf, &got) == 0);
	pthread_join(p, nullptr);
	pthread_attr_destroy(&attr);
	CHECK(got == 512 * 1024);

	constexpr size_t kWanted = 2 * 1024 * 1024;
	std::atomic<size_t> size{0};
	auto held = std::make_shared<int>(7);
	std::thread t([&size, held] { size = StackSize() + *held - 7; });
	CHECK(t.joinable());
	t.join();
	CHECK(size == kWanted);
	CHECK(held.use_count() == 1);

	auto f = std::async(std::launch::async, [] { return StackSize(); });
	CHECK(f.get() == kWanted);

	CHECK(pthread_create(&p, nullptr, StackSizeOf, &got) == 0);
	pthread_join(p, nullptr);
	CHECK(got == kWanted);

	if (s_failures)
		return 1;
	std::printf("thread_stack_test: all passed\n");
	return 0;
}
