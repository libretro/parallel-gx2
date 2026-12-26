	// OSDynLoad_AcquireInternal's name as it was
	void oracle_module_name(const char* libName, char* out)
	{
		// truncate path
		sint32 fileNameStartIndex = 0;
		sint32 tempLen = (sint32)strlen(libName);
		for (sint32 i = tempLen - 1; i >= 0; i--)
		{
			if (libName[i] == '/')
			{
				fileNameStartIndex = i + 1;
				break;
			}
		}
		// truncate file extension
		char tempLibName[512];
		strcpy(tempLibName, libName + fileNameStartIndex);
		tempLen = (sint32)strlen(tempLibName);
		for (sint32 i = tempLen - 1; i >= 0; i--)
		{
			if (tempLibName[i] == '.')
			{
				tempLibName[i] = '\0';
				break;
			}
		}
		strcpy(out, tempLibName);
	}

	// the notify record as it was filled
	void oracle_info(OSDynLoad_NotifyData* notifyData, RPLModule* module)
	{
		notifyData->name = module->ppcName.GetMPTR();

		notifyData->textAddr = module->regionMappingBase_text.GetBEValue();
		notifyData->textOffset = module->regionMappingBase_text.GetMPTR() - module->regionOrigAddr_text;
		notifyData->textSize = module->regionSize_text;

		notifyData->dataAddr = module->regionMappingBase_data;
		notifyData->dataOffset = module->regionMappingBase_data - module->regionOrigAddr_data;
		notifyData->dataSize = module->regionSize_data;

		notifyData->readAddr = module->regionMappingBase_data;
		notifyData->readOffset = module->regionMappingBase_data - module->regionOrigAddr_data;
		notifyData->readSize = module->regionSize_data;

	}
