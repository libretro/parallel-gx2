	struct ProcUIInternalCallbackEntry
	{
		coreinit::OSAlarm_t alarm;
		uint64be tickDelay;
		MEMPTR<void> funcPtr;
		MEMPTR<void> userParam;
		sint32be priority;
		MEMPTR<ProcUIInternalCallbackEntry> next;
	};
	static_assert(sizeof(ProcUIInternalCallbackEntry) == 0x70);

	struct ProcUICallbackList
	{
		MEMPTR<ProcUIInternalCallbackEntry> first;
	};
	static_assert(sizeof(ProcUICallbackList) == 0x4);

	// AddCallbackInternal as it was, from its allocated entry on
	void oracle_add(ProcUIInternalCallbackEntry* entry, void* funcPtr, void* userParam, uint64 tickDelay, sint32 priority, ProcUICallbackList& callbackList)
	{
		entry->funcPtr = funcPtr;
		entry->userParam = userParam;
		entry->tickDelay = tickDelay;
		entry->priority = priority;
		ProcUIInternalCallbackEntry* cur = callbackList.first;
		cur = callbackList.first;
		if (!cur || cur->priority > priority)
		{
			// insert as the first element
			entry->next = cur;
			callbackList.first = entry;
		}
		else
		{
			// find the correct position to insert
			while (cur->next && cur->next->priority < priority)
				cur = cur->next;
			entry->next = cur->next;
			cur->next = entry;
		}
	}


	uint32 ProcUICalcMemorySize(uint32 numCallbacks)
	{
		// each callback entry is 0x70 bytes with 0x14 bytes of allocator overhead (for ExpHeap). But for some reason proc_ui on 5.5.5 seems to reserve 0x8C0 bytes per callback?
		uint32 stackReserveSize = (Espresso::CORE_COUNT + 1) * s_coreThreadStackSize; // 3 core threads + 1 message receive thread
		uint32 callbackReserveSize = 0x8C0 * numCallbacks;
		return stackReserveSize + callbackReserveSize + 100;
	}
