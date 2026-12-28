uint32 LatteShaderRecompiler_getAttributeSize(Latte::E_HWFMT format)
{
	if (format == Latte::E_HWFMT::HWFMT_32_32_32_32 || format == Latte::E_HWFMT::HWFMT_32_32_32_32_FLOAT)
		return 4 * 4;
	else if (format == Latte::E_HWFMT::HWFMT_32_32_32 || format == Latte::E_HWFMT::HWFMT_32_32_32_FLOAT)
		return 3 * 4;
	else if (format == Latte::E_HWFMT::HWFMT_32_32 || format == Latte::E_HWFMT::HWFMT_32_32_FLOAT)
		return 2 * 4;
	else if (format == Latte::E_HWFMT::HWFMT_32 || format == Latte::E_HWFMT::HWFMT_32_FLOAT)
		return 1 * 4;
	else if (format == Latte::E_HWFMT::HWFMT_16_16_16_16 || format == Latte::E_HWFMT::HWFMT_16_16_16_16_FLOAT)
		return 4 * 2;
	else if (format == Latte::E_HWFMT::HWFMT_16_16 || format == Latte::E_HWFMT::HWFMT_16_16_FLOAT)
		return 2 * 2;
	else if (format == Latte::E_HWFMT::HWFMT_16 || format == Latte::E_HWFMT::HWFMT_16_FLOAT)
		return 1 * 2;
	else if (format == Latte::E_HWFMT::HWFMT_8_8_8_8)
		return 4 * 1;
	else if (format == Latte::E_HWFMT::HWFMT_8_8)
		return 2 * 1;
	else if (format == Latte::E_HWFMT::HWFMT_8)
		return 1 * 1;
	else if (format == Latte::E_HWFMT::HWFMT_2_10_10_10)
		return 4;
	else
		cemu_assert_unimplemented();
	return 0;
}

uint32 LatteShaderRecompiler_getAttributeAlignment(Latte::E_HWFMT format)
{
	if (format == Latte::E_HWFMT::HWFMT_32_32_32_32 || format == Latte::E_HWFMT::HWFMT_32_32_32_32_FLOAT)
		return 4;
	else if (format == Latte::E_HWFMT::HWFMT_32_32_32 || format == Latte::E_HWFMT::HWFMT_32_32_32_FLOAT)
		return 4;
	else if (format == Latte::E_HWFMT::HWFMT_32_32 || format == Latte::E_HWFMT::HWFMT_32_32_FLOAT)
		return 4;
	else if (format == Latte::E_HWFMT::HWFMT_32 || format == Latte::E_HWFMT::HWFMT_32_FLOAT)
		return 4;
	else if (format == Latte::E_HWFMT::HWFMT_16_16_16_16 || format == Latte::E_HWFMT::HWFMT_16_16_16_16_FLOAT)
		return 2;
	else if (format == Latte::E_HWFMT::HWFMT_16_16 || format == Latte::E_HWFMT::HWFMT_16_16_FLOAT)
		return 2;
	else if (format == Latte::E_HWFMT::HWFMT_16 || format == Latte::E_HWFMT::HWFMT_16_FLOAT)
		return 2;
	else if (format == Latte::E_HWFMT::HWFMT_8_8_8_8)
		return 1;
	else if (format == Latte::E_HWFMT::HWFMT_8_8)
		return 1;
	else if (format == Latte::E_HWFMT::HWFMT_8)
		return 1;
	else if (format == Latte::E_HWFMT::HWFMT_2_10_10_10)
		return 4;
	else
		cemu_assert_unimplemented();
	return 4;
}

uint64 CalculateCacheHash(void* programCode, uint32 programSize)
{
	uint32* programCodeU32 = (uint32*)programCode;
	uint64 progHash1 = 0;
	uint64 progHash2 = 0;
	for (uint32 i = 0; i < programSize / 4; i++)
	{
		uint32 temp = programCodeU32[i];
		progHash1 += (uint64)temp;
		progHash2 ^= (uint64)temp;
		progHash1 = (progHash1 << 3) | (progHash1 >> 61);
		progHash2 = (progHash2 >> 7) | (progHash2 << 57);
	}

	// todo - we should incorporate the value of VGT_INSTANCE_STEP_RATE_0/1 into the hash since it affects the generated LatteFetchShader object
	//        However, this would break compatibility with shader caches and gfx packs due to altering the shader base hashes

	return progHash1 + progHash2;
}
