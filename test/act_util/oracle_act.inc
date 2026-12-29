// from iosu_act.cpp
sint32 iosuAct_getAccountIndexBySlot(uint8 slot)
{
	if (slot == iosu::act::ACT_SLOT_CURRENT)
		return 0;
	if (slot == 0xFF)
		return 0; // ?
	cemu_assert_debug(slot != 0);
	cemu_assert_debug(slot <= IOSU_ACT_ACCOUNT_MAX_COUNT);
	return slot - 1;
}

// the name loop of nnActExport_GetMiiNameEx (nn_act.cpp), its buffers given
void GetMiiNameLoop(uint16be* miiName, const FFLData_t* miiData)
{
	// extract name
	sint32 miiNameLength = 0;
	for (sint32 i = 0; i < MII_FFL_NAME_LENGTH; i++)
	{
		miiName[i] = miiData->miiName[i];
		if (miiData->miiName[i] == (const uint16be)'\0')
			break;
		miiNameLength = i + 1;
	}
	miiName[miiNameLength] = '\0';
}
