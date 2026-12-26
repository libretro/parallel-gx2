typedef struct
{
	MPTR argv[32];
	uint32be argc;
	char argStorage[0x1000];
}coreinitInit_t;

coreinitInit_t* _coreinitInfo = nullptr;

sint32 argStorageIndex;

void _AddArg(const char* arg, sint32 len)
{
	uint32 argc = _coreinitInfo->argc;

	char* argStorageStr = _coreinitInfo->argStorage + argStorageIndex;
	memcpy(argStorageStr, arg, len);
	argStorageStr[len] = '\0';
	argStorageIndex += (sint32)strlen(arg) + 1;

	_coreinitInfo->argv[argc] = _swapEndianU32(memory_getVirtualOffsetFromPointer(argStorageStr));
	_coreinitInfo->argc = argc+1;
}

sint32 _GetArgLength(const char* arg)
{
	sint32 c = 0;
	while (*arg)
	{
		if (*arg == ' ')
			break; // end at whitespace
		cemu_assert_debug(*arg != '\"' && *arg != '\''); // todo
		arg++;
		c++;
	}
	return c;
}

// CafeInit as it was up to its registers, the path and the launch's string given
void oracle_cafe_init(const std::string& _pathToExecutable, const std::string& argStr)
{
	// extract executable filename
	sint32 rpxPathStart = (sint32)_pathToExecutable.size() - 1;
	if (rpxPathStart > 0)
	{
		while (rpxPathStart > 0 && _pathToExecutable[rpxPathStart-1] != '/')
			rpxPathStart--;
	}
	else
	{
		rpxPathStart = 0;
	}

	std::string_view rpxFileName(_pathToExecutable.data() + rpxPathStart, _pathToExecutable.size() - rpxPathStart);

	argStorageIndex = 0;
	_coreinitInfo->argc = 0;
	_AddArg(rpxFileName.data(), rpxFileName.size());
	strcpy((char*)_coreinitInfo->argStorage, std::string(rpxFileName).c_str());

	std::string _argStr = argStr;
	const char* argString = _argStr.c_str();
	// attach parameters from arg string
	if (argString && argString[0] != '\0')
	{
		const char* t = strstr(argString, ".rpx");
		if (t)
		{
			t += 4;
			while (*t)
			{
				// skip all whitespace
				while (*t)
				{
					if (*t == ' ')
					{
						t++;
					}
					else
						break;
				}
				// get length of arg
				sint32 argLength = _GetArgLength(t);
				if (argLength > 0)
				{
					// add arg
					_AddArg(t, argLength);
					// next
					t += argLength;
				}
			}
		}
		else
		{
			cemuLog_logDebug(LogType::Force, "Unable to find end of rpx file name in arg string");
		}
	}
}
