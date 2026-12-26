// coreinit_MEM.cpp's heap table and lists as they were
#define MEM_MAX_HEAP_TABLE (0x20)

	sint32 g_heapTableCount = 0;
	MEMHeapBase* g_heapTable[MEM_MAX_HEAP_TABLE] = {};

	bool MEMHeapTable_Add(MEMHeapBase* heap)
	{
		if (g_heapTableCount >= MEM_MAX_HEAP_TABLE)
			return false;
		g_heapTable[g_heapTableCount] = heap;
		g_heapTableCount++;
		return true;
	}

	bool MEMHeapTable_Remove(MEMHeapBase* heap)
	{
		if (g_heapTableCount == 0)
			return false;

		if (g_heapTableCount > MEM_MAX_HEAP_TABLE)
			return false;

		for (sint32 i = 0; i < g_heapTableCount; ++i)
		{
			if (g_heapTable[i] == heap)
			{
				g_heapTable[i] = nullptr;
				g_heapTableCount--;

				if (g_heapTableCount == 0)
					return true;

				if (i >= g_heapTableCount)
					return true;

				cemu_assert_debug(i < MEM_MAX_HEAP_TABLE);
				for (; i < g_heapTableCount; ++i)
				{
					g_heapTable[i] = g_heapTable[i + 1];
				}

				cemu_assert_debug(i < MEM_MAX_HEAP_TABLE);
				g_heapTable[i] = nullptr;

				return true;
			}
		}

		return false;
	}

	MEMHeapBase* _MEMList_FindContainingHeap(MEMList* list, MEMHeapBase* heap)
	{
		for (MEMHeapBase* obj = (MEMHeapBase*)MEMGetFirstListObject(list); obj; obj = (MEMHeapBase*)MEMGetNextListObject(list, obj))
		{
			if (obj->heapStart.GetPtr() <= heap && heap < obj->heapEnd.GetPtr())
			{
				const MEMHeapHandle containHeap = _MEMList_FindContainingHeap(&obj->childList, heap);
				return containHeap ? containHeap : obj;
			}
		}

		return nullptr;
	}

	bool MEMList_ContainsHeap(MEMList* list, MEMHeapBase* heap)
	{
		for (MEMHeapBase* obj = (MEMHeapBase*)MEMGetFirstListObject(list); obj; obj = (MEMHeapBase*)MEMGetNextListObject(list, obj))
		{
			if (obj == heap)
				return true;
		}

		return false;
	}

#define GET_MEM_LINK(__obj__,__offset__) ((MEMLink*)((uintptr_t)__obj__ + (uint16)__offset__))

	void* MEMGetFirstListObject(MEMList* list)
	{
		return MEMGetNextListObject(list, nullptr);
	}

	void MEMList_SetSingleObject(MEMList* list, void* object)
	{
		cemu_assert_debug(list != nullptr);
		cemu_assert_debug(object != nullptr);

		MEMLink* link = GET_MEM_LINK(object, list->offset);
		link->prev = nullptr;
		link->next = nullptr;

		list->numObjects = list->numObjects + 1;
		list->head = object;
		list->tail = object;
	}

	void MEMInitList(MEMList* list, uint32 offset)
	{
		cemu_assert_debug(list != nullptr);
		cemu_assert(offset <= 0xFFFF);
		memset(list, 0x00, sizeof(MEMLink));
		list->offset = (uint16)offset;
	}

	void MEMAppendListObject(MEMList* list, void* object)
	{
		cemu_assert_debug(list != nullptr);
		cemu_assert_debug(object != nullptr);

		if (list->head)
		{
			list->numObjects = list->numObjects + 1;

			MEMLink* link = GET_MEM_LINK(object, list->offset);
			link->prev = list->tail;
			link->next = nullptr;

			MEMLink* tailLink = GET_MEM_LINK(list->tail.GetPtr(), list->offset);
			tailLink->next = object;

			list->tail = object;
		}
		else
			MEMList_SetSingleObject(list, object);
	}

	void MEMPrependListObject(MEMList* list, void* object)
	{
		cemu_assert_debug(list != nullptr);
		cemu_assert_debug(object != nullptr);

		MEMPTR<void> headObject = list->head;
		if (headObject)
		{
			list->numObjects = list->numObjects + 1;

			MEMLink* link = GET_MEM_LINK(object, list->offset);
			link->prev = nullptr;
			link->next = headObject;

			MEMLink* headLink = GET_MEM_LINK(headObject.GetPtr(), list->offset);
			headLink->prev = object;

			list->head = object;
		}
		else
			MEMList_SetSingleObject(list, object);
	}

	void MEMRemoveListObject(MEMList* list, void* object)
	{
		cemu_assert_debug(list != nullptr);
		cemu_assert_debug(object != nullptr);

		MEMLink* link = GET_MEM_LINK(object, list->offset);

		MEMPTR<void> prevObject = link->prev;
		if (prevObject)
		{
			MEMLink* prevLink = GET_MEM_LINK(prevObject.GetPtr(), list->offset);
			prevLink->next = link->next;
		}
		else
			list->head = link->next;

		MEMPTR<void> nextObject = link->next;
		if (nextObject)
		{
			MEMLink* nextLink = GET_MEM_LINK(nextObject.GetPtr(), list->offset);
			nextLink->prev = prevObject;
		}
		else
			list->tail = prevObject;

		link->prev = nullptr;
		link->next = nullptr;

		list->numObjects = list->numObjects - 1;
	}

	void* MEMGetNextListObject(MEMList* list, void* object)
	{
		cemu_assert_debug(list != nullptr);

		if (!object)
			return list->head.GetPtr();

		MEMLink* result = GET_MEM_LINK(object, list->offset);
		return result->next.GetPtr();
	}

	void* MEMGetPrevListObject(MEMList* list, void* object)
	{
		cemu_assert_debug(list != nullptr);

		if (!object)
			return list->tail.GetPtr();

		MEMLink* result = GET_MEM_LINK(object, list->offset);
		return result->prev.GetPtr();
	}

	void* MEMGetNthListObject(MEMList* list, uint32 index)
	{
		cemu_assert_debug(list != nullptr);

		void* result = MEMGetNextListObject(list, nullptr);
		for (uint32 i = 0; i != index; ++i)
		{
			result = MEMGetNextListObject(list, result);
		}

		return result;
	}
