#pragma once

#include "util/highresolutiontimer/hr_timer.h"

using HRTick = uint64;

// The host's monotonic clock, over the C (hr_timer.c)
class HighResolutionTimer
{
public:
	HighResolutionTimer()
	{
		m_timePoint = 0;
	}

	HRTick getTick() const
	{
		return m_timePoint;
	}

	uint64 getTickInSeconds() const
	{
		return m_timePoint / hr_timer_frequency();
	}

	// return time difference in seconds, this is an utility function mainly intended for debugging/benchmarking purposes. Avoid using doubles for precise timing
	static double getTimeDiff(HRTick startTime, HRTick endTime)
	{
		return (double)(endTime - startTime) / (double)hr_timer_frequency();
	}

	// returns tick difference and frequency
	static uint64 getTimeDiffEx(HRTick startTime, HRTick endTime, uint64& freq)
	{
		freq = hr_timer_frequency();
		return endTime - startTime;
	}

	static HighResolutionTimer now() { return HighResolutionTimer(hr_timer_now()); }
	static HRTick getFrequency() { return hr_timer_frequency(); }

	static HRTick microsecondsToTicks(uint64 microseconds)
	{
		return hr_timer_us_to_ticks(microseconds);
	}

	static uint64 ticksToMicroseconds(HRTick ticks)
	{
		return hr_timer_ticks_to_us(ticks);
	}

private:
	HighResolutionTimer(uint64 timePoint) : m_timePoint(timePoint) {};

	uint64 m_timePoint;
};

// benchmark helper utility
// measures time between Start() and Stop() call
class BenchmarkTimer
{
public:
	void Start()
	{
		m_startTime = HighResolutionTimer::now().getTick();
	}

	void Stop()
	{
		m_stopTime = HighResolutionTimer::now().getTick();
	}

	double GetElapsedMilliseconds() const
	{
		cemu_assert_debug(m_startTime != 0 && m_stopTime != 0);
		cemu_assert_debug(m_startTime <= m_stopTime);
		uint64 tickDif = m_stopTime - m_startTime;
		double freq = (double)HighResolutionTimer::now().getFrequency();
		double elapsedMS = (double)tickDif * 1000.0 / freq;
		return elapsedMS;
	}

private:
	HRTick m_startTime{};
	HRTick m_stopTime{};
};
