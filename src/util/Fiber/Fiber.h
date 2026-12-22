#pragma once

#include "util/Fiber/host_fiber.h"

// A fiber guest threads run on, over the C (host_fiber.c)
class Fiber
{
public:
	Fiber(void(*FiberEntryPoint)(void* userParam), void* userParam, void* privateData)
		: m_fiber(host_fiber_create(FiberEntryPoint, userParam, privateData))
	{
		if (!m_fiber)
			OutOfMemory();
	}
	~Fiber() { host_fiber_destroy(m_fiber); }
	Fiber(const Fiber&) = delete;
	Fiber& operator=(const Fiber&) = delete;

	static Fiber* PrepareCurrentThread(void* privateData = nullptr)
	{
		return new Fiber(host_fiber_prepare_thread(privateData));
	}
	static void Switch(Fiber& targetFiber) { host_fiber_switch(targetFiber.m_fiber); }
	static void* GetFiberPrivateData() { return host_fiber_private(); }
	// the same, or nullptr on a thread no fiber was prepared on
	static void* TryGetFiberPrivateData() { return host_fiber_private(); }

	// Labels the fiber for crash reports. On Android it names the fiber in the
	// report of a switch to one that is already running; the other backends
	// ignore it.
	void SetDebugName(const char* name) { host_fiber_set_name(m_fiber, name); }

	// Starts the fiber over at FiberEntryPoint, its stack kept where the
	// backend can (a fiber made with an entry point, not running, and not to
	// be returned to where it stopped)
	void Restart(void(*FiberEntryPoint)(void* userParam), void* userParam)
	{
		if (!host_fiber_restart(m_fiber, FiberEntryPoint, userParam))
			OutOfMemory();
	}
private:
	explicit Fiber(host_fiber_t* fiber) : m_fiber(fiber)
	{
		if (!m_fiber)
			OutOfMemory();
	}
	// there is no way on: the caller is about to switch to a fiber that has
	// nowhere to run
	[[noreturn]] static void OutOfMemory() { std::abort(); }

	host_fiber_t* m_fiber;
};
