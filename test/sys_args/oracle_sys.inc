typedef struct
{
	char* argument;
	uint32 size;
	uint8* data;
}deserializedArg_t;

uint32 _sysArg_packSize = 0;

void clearSysArgs()
{
	_sysArg_packSize = 0;
}

void deserializeSysArg(deserializedArg_t* deserializedArg)
{
	if (strcmp(deserializedArg->argument, "sys:pack") == 0)
		_sysArg_packSize = deserializedArg->size;
	// todo
}

sint32 _deserializeSysArgsEx2(uint8* copyDataPtr, sint32 copyDataSize, void(*cbDeserializeArg)(deserializedArg_t* deserializedArg, void* customParam), void* customParam)
{
	sint32 idx = copyDataSize - 1;
	sint32 argSlotIndex = 0;
	while (idx >= 0)
	{
		if (copyDataPtr[idx] == '>')
		{
			// find matching '<'
			sint32 idxStart = idx;
			while (true)
			{
				idxStart--;
				if (idxStart < 0)
					return 1;
				if (copyDataPtr[idxStart] == '<')
					break;
			}
			sint32 idxDataEnd = idxStart;
			idxStart++;
			// parse argument name
			char argumentName[64];
			sint32 idxCurrent = idxStart;
			while( idxCurrent <= idx )
			{
				argumentName[idxCurrent - idxStart] = copyDataPtr[idxCurrent];
				if ((idxCurrent - idxStart) >= 60)
					return 1;
				if (copyDataPtr[idxCurrent] == ' ' || copyDataPtr[idxCurrent] == '>')
				{
					argumentName[idxCurrent - idxStart] = '\0';
					break;
				}
				idxCurrent++;
			}
			// parse size (if any)
			while (copyDataPtr[idxCurrent] == ' ')
				idxCurrent++;
			sint32 argumentDataSize;
			if (copyDataPtr[idxCurrent] == '>')
			{
				argumentDataSize = 0;
			}
			else if ((copyDataSize - idxCurrent) >= 5 && memcmp(copyDataPtr+idxCurrent, "size", 4) == 0)
			{
				idxCurrent += 4;
				// skip whitespaces and '='
				while (copyDataPtr[idxCurrent] == ' ' || copyDataPtr[idxCurrent] == '=')
					idxCurrent++;
				// parse size value
				char tempSizeStr[32];
				sint32 sizeParamLen = idx - idxCurrent;
				if (sizeParamLen < 0 || sizeParamLen >= 30)
					return 1;
				memcpy(tempSizeStr, copyDataPtr+idxCurrent, sizeParamLen);
				tempSizeStr[sizeParamLen] = '\0';
				argumentDataSize = atol(tempSizeStr);
			}
			else
			{
				assert_dbg();
				return 1;
			}
			cemu_assert(argumentDataSize >= 0 && argumentDataSize < 1024*1024*8); // sanity check. Figure out what the limits are on real HW
			cemu_assert(idxStart >= (argumentDataSize + 1));
			idx = idxStart - argumentDataSize - 1; // beginning of data
			deserializedArg_t deserializedArg = { 0 };
			deserializedArg.argument = argumentName;
			cemu_assert((idx + argumentDataSize) <= copyDataSize);
			deserializedArg.size = argumentDataSize;
			deserializedArg.data = copyDataPtr + idx;
			deserializeSysArg(&deserializedArg);
			if (cbDeserializeArg)
				cbDeserializeArg(&deserializedArg, customParam);

			idx--;
		}
		else if (copyDataPtr[idx] == ']')
		{
			assert_dbg();
		}
		else
			return 1;
	}
	return 0;
}

struct
{
	uint64 t0;
	uint64 t1;
	uint64 t2;
}systemApplicationTitleId[] = {
	{ 0x5001010040000, 0x5001010040100, 0x5001010040200 }, // Wii U Menu
	{ 0x5001010047000, 0x5001010047100, 0x5001010047200 }, // System Settings
	{ 0x5001010048000, 0x5001010048100, 0x5001010048200 }, // Parental Controls
	{ 0x5001010049000, 0x5001010049100, 0x5001010049200 }, // User Settings
	{ 0x500101004A000, 0x500101004A100, 0x500101004A200 }, // Mii Maker
	{ 0x500101004B000, 0x500101004B100, 0x500101004B200 }, // Account Settings
	{ 0x500101004C000, 0x500101004C100, 0x500101004C200 }, // Daily Log
	{ 0x500101004D000, 0x500101004D100, 0x500101004D200 }, // Notifications
	{ 0x500101004E000, 0x500101004E100, 0x500101004E200 }, // Health and Safety Information
	{ 0x5001B10059000, 0x5001B10059100, 0x5001B10059200 }, // Wii U Electronic Manual
	{ 0x500101005A000, 0x500101005A100, 0x500101005A200 }, // Wii U Chat
	{ 0x5001010062000, 0x5001010062100, 0x5001010062200 }  // Software/Data Transfer
};

uint64 _SYSGetSystemApplicationTitleIdByProdArea(uint32 systemApplicationId, uint32 platformRegion)
{
	if (systemApplicationId >= (sizeof(systemApplicationTitleId) / sizeof(systemApplicationTitleId[0])) )
		assert_dbg();

	if (platformRegion == 1)
	{
		return systemApplicationTitleId[systemApplicationId].t0;
	}
	else if (platformRegion == 4 || platformRegion == 8)
	{
		return systemApplicationTitleId[systemApplicationId].t2;
	}
	return systemApplicationTitleId[systemApplicationId].t1;
}

void sysappExport_SYSGetUPIDFromTitleID(PPCInterpreter_t* hCPU)
{
	ppcDefineParamU64(titleId, 0);
	uint32 titleIdHigh = (titleId >> 32);
	uint32 titleIdLow = (uint32)(titleId & 0xFFFFFFFF);
	if ((titleIdHigh & 0xFFFF0000) != 0x50000)
	{
		osLib_returnFromFunction(hCPU, -1);
		return;
	}
	if ((titleIdLow & 0xF0000000) != 0x10000000)
	{
		osLib_returnFromFunction(hCPU, -1);
		return;
	}
	uint32 titleId_type = (titleIdHigh & 0xFF);

	if (titleId_type == 0x30)
	{
		// applet
		uint32 ukn = ((titleIdLow >> 12) & 0xFFFF);
		if (ukn < 0x10)
		{
			osLib_returnFromFunction(hCPU, -1);
			return;
		}
		else if (ukn <= 0x19)
		{
			uint8 appletTable10[10] = { 5,6,8,3,0xA,0xB,9,4,0xC,7 };
			osLib_returnFromFunction(hCPU, appletTable10[ukn - 0x10]);
			return;
		}
		else if (ukn <= 0x20)
		{
			assert_dbg();
			osLib_returnFromFunction(hCPU, -1);
			return;
		}
		else if (ukn <= 0x29)
		{
			uint8 appletTable20[10] = {5,6,8,3,0xA,0xB,9,4,0xC,7};
			osLib_returnFromFunction(hCPU, appletTable20[ukn-0x20]);
			return;
		}
		assert_dbg();
		osLib_returnFromFunction(hCPU, -1);
		return;
	}
	else if (titleId_type == 0x10)
	{
		// system application
		if (((titleIdLow >> 12) & 0xFFFF) == 0x40)
		{
			// Wii U menu
			osLib_returnFromFunction(hCPU, 2);
			return;
		}
		osLib_returnFromFunction(hCPU, 0xF);
		return;
	}
	else if (titleId_type == 0x00 || titleId_type == 0x02)
	{
		osLib_returnFromFunction(hCPU, 0xF);
		return;
	}
	osLib_returnFromFunction(hCPU, -1);
}
