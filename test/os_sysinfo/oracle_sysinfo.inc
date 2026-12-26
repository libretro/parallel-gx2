	// InitializeSystemInfo as it was, its record filled
	void oracle_fill(OSSystemInfo* g_system_info, uint64 ppcCyclesSince2000)
	{
		g_system_info->busClock = ESPRESSO_BUS_CLOCK;
		g_system_info->coreClock = ESPRESSO_CORE_CLOCK;
		g_system_info->ticksSince2000 = ESPRESSO_CORE_CLOCK_TO_TIMER_CLOCK(ppcCyclesSince2000);
		g_system_info->l2cacheSize[0] = 512*1024; // 512KB // 512KB
		g_system_info->l2cacheSize[1] = 2*1024*1924; // 2MB
		g_system_info->l2cacheSize[2] = 512*1024; // 512KB
		g_system_info->coreClockToBusClockRatio = 5;
	}
