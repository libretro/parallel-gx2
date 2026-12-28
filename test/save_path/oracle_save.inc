	bool GetAbsoluteFullPath(uint32 persistentId, const char* subDir, char* outPath)
	{
		int size;
		if (persistentId != 0)
		{
			if (subDir)
				size = snprintf(outPath, SAVE_MAX_PATH_SIZE - 1, "/vol/save/%08x/%s", persistentId, subDir);
			else
				size = snprintf(outPath, SAVE_MAX_PATH_SIZE - 1, "/vol/save/%08x/", persistentId);
		}
		else
		{
			if (subDir)
				size = snprintf(outPath, SAVE_MAX_PATH_SIZE - 1, "/vol/save/common/%s", subDir);
			else
				size = snprintf(outPath, SAVE_MAX_PATH_SIZE - 1, "/vol/save/common/");
		}

		if (size < SAVE_MAX_PATH_SIZE - 1)
			return true;
		return false;
	}

	FS_RESULT GetAbsoluteFullPathOtherApplication(uint32 persistentId, uint64 titleId, const char* subDir, char* outPath)
	{
		uint32be applicationBox;
		if(acp::ACPGetApplicationBox(&applicationBox, titleId) != acp::ACPStatus::SUCCESS)
			return FS_RESULT::NOT_FOUND;

		sint32 written = 0;
		if(applicationBox == 3)
		{
			if(persistentId != 0)
			{
				if (subDir)
					written = snprintf(outPath, SAVE_MAX_PATH_SIZE - 1, "/vol/storage_mlc01/usr/save/%08x/%08x/user/%08x/%s",
						GetTitleIdHigh(titleId), GetTitleIdLow(titleId), persistentId, subDir);
				else
					written = snprintf(outPath, SAVE_MAX_PATH_SIZE - 1, "/vol/storage_mlc01/usr/save/%08x/%08x/user/%08x/",
						GetTitleIdHigh(titleId), GetTitleIdLow(titleId), persistentId);
			}
			else
			{
				if (subDir)
					written = snprintf(outPath, SAVE_MAX_PATH_SIZE - 1, "/vol/storage_mlc01/usr/save/%08x/%08x/user/common/%s",
						GetTitleIdHigh(titleId), GetTitleIdLow(titleId), subDir);
				else
					written = snprintf(outPath, SAVE_MAX_PATH_SIZE - 1, "/vol/storage_mlc01/usr/save/%08x/%08x/user/common/",
						GetTitleIdHigh(titleId), GetTitleIdLow(titleId));
			}
		}
		else if(applicationBox == 4)
		{
			cemu_assert_unimplemented();
		}
		else
			return FS_RESULT::NOT_FOUND;

		if (written < SAVE_MAX_PATH_SIZE - 1)
			return FS_RESULT::SUCCESS;

		cemu_assert_suspicious();
		return FS_RESULT::FATAL_ERROR;
	}

	// SAVEInit's directories as it made them
	void oracle_title_dirs(uint64 titleId, std::vector<std::string>& made)
	{
		uint32 high = GetTitleIdHigh(titleId) & (~0xC);
		uint32 low = GetTitleIdLow(titleId);

		sint32 fscStatus = FSC_STATUS_FILE_NOT_FOUND;
		char path[256];
		sprintf(path, "%susr/save/%08x/", "/vol/storage_mlc01/", high);
		fsc_createDir(path, &fscStatus);
		sprintf(path, "%susr/save/%08x/%08x/", "/vol/storage_mlc01/", high, low);
		fsc_createDir(path, &fscStatus);
		sprintf(path, "%susr/save/%08x/%08x/meta/", "/vol/storage_mlc01/", high, low);
		fsc_createDir(path, &fscStatus);

	}
