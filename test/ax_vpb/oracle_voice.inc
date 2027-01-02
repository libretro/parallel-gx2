	inline void AXSetSyncFlag(AXVPB* vpb, uint32 flags)
	{
		vpb->sync = (uint32be)((uint32)vpb->sync | flags);
	}

	inline void AXResetSyncFlag(AXVPB* vpb, uint32 flags)
	{
		vpb->sync = (uint32be)((uint32)vpb->sync & ~flags);
	}

	sint32 AXIsValidDevice(sint32 device, sint32 deviceIndex)
	{
		if (device == AX_DEV_TV)
		{
			if (deviceIndex != 0)
				return -2;
		}
		else if (device == AX_DEV_DRC)
		{
			if (deviceIndex != 0 && deviceIndex != 1)
				return -2;
		}
		else if (device == AX_DEV_TV)
		{
			if (deviceIndex < 0 || deviceIndex >= 4)
				return -2;
		}
		else
			return -1;
		return 0;
	}


	void __AXSetVoiceChannelMix(AXCHMIX_DEPR* mixOut, AXCHMIX_DEPR* mixIn, sint16* mixMask)
	{
		for (sint32 i = 0; i < AX_BUS_COUNT; i++)
		{
			mixOut[i].vol = mixIn[i].vol;
			mixOut[i].delta = mixIn[i].delta;
			if (mixIn[i].delta)
				mixMask[i] = 3;
			else if (mixIn[i].vol)
				mixMask[i] = 1;
			else
				mixMask[i] = 0;
		}
	}

	sint32 AXSetVoiceDeviceMix(AXVPB* vpb, sint32 device, sint32 deviceIndex, AXCHMIX_DEPR* mix)
	{
		if (vpb == nullptr)
			return -4;
		if (mix == nullptr)
			return -3;
		sint32 r = oracle::AXIsValidDevice(device, deviceIndex);
		if (r)
			return r;
		AXVPBInternal_t* internal = __AXVPBInternalVoiceArray + (sint32)vpb->index;
		sint32 channelCount;

		uint16* deviceMixMask;
		AXCHMIX_DEPR* voiceMix;
		if (device == AX_DEV_TV)
		{
			channelCount = AX_TV_CHANNEL_COUNT;
			voiceMix = internal->deviceMixTV + deviceIndex * 0x60 / 4;
			deviceMixMask = internal->deviceMixMaskTV;
		}
		else if (device == AX_DEV_DRC)
		{
			channelCount = AX_DRC_CHANNEL_COUNT;
			voiceMix = internal->deviceMixDRC + deviceIndex * 16;
			deviceMixMask = internal->deviceMixMaskDRC + deviceIndex * AX_BUS_COUNT;
		}
		else if (device == AX_DEV_RMT)
		{
			assert_dbg();
			channelCount = AX_RMT_CHANNEL_COUNT;
		}
		sint16 updatedMixMask[AX_BUS_COUNT];
		for (sint32 i = 0; i < AX_BUS_COUNT; i++)
		{
			updatedMixMask[i] = 0;
		}
		sint16 channelMixMask[AX_BUS_COUNT];
		for (sint32 c = 0; c < channelCount; c++)
		{
			oracle::__AXSetVoiceChannelMix(voiceMix, mix, channelMixMask);
			for (sint32 i = 0; i < AX_BUS_COUNT; i++)
			{
				updatedMixMask[i] |= (channelMixMask[i] << (c * 2));
			}
			// next channel
			voiceMix += AX_BUS_COUNT;
			mix += AX_BUS_COUNT;
		}
		for (sint32 i = 0; i < AX_BUS_COUNT; i++)
		{
			deviceMixMask[i] = _swapEndianU16(updatedMixMask[i]);
		}
		vpb->sync = (uint32)vpb->sync | (AX_SYNCFLAG_DEVICEMIXMASK | AX_SYNCFLAG_DEVICEMIX);
		AXVoiceProtection_Acquire(vpb);
		return 0;
	}

	void AXSetVoiceState(AXVPB* vpb, sint32 voiceState)
	{
		if (vpb->playbackState != (uint32be)voiceState)
		{
			vpb->playbackState = voiceState;
			AXVPBInternal_t* internal = __AXVPBInternalVoiceArray + (sint32)vpb->index;
			internal->playbackState = _swapEndianU16(voiceState);
			oracle::AXSetSyncFlag(vpb, AX_SYNCFLAG_PLAYBACKSTATE);
			AXVoiceProtection_Acquire(vpb);
			if (voiceState == 0)
			{
				vpb->depop = (uint32be)1;
			}
		}
	}

	sint32 AXIsVoiceRunning(AXVPB* vpb)
	{
		AXVPBInternal_t* internal = __AXVPBInternalVoiceArray + (sint32)vpb->index;
		return (_swapEndianU16(internal->playbackState) == 1) ? 1 : 0;
	}

	void AXSetVoiceType(AXVPB* vpb, uint16 voiceType)
	{
		AXVPBInternal_t* internal = __AXVPBInternalVoiceArray + (sint32)vpb->index;
		internal->voiceType = _swapEndianU16(voiceType);
		oracle::AXSetSyncFlag(vpb, AX_SYNCFLAG_VOICETYPE);
		AXVoiceProtection_Acquire(vpb);
	}

	void AXSetVoiceAdpcm(AXVPB* vpb, AXPBADPCM_t* adpcm)
	{
		AXVPBInternal_t* internal = __AXVPBInternalVoiceArray + (sint32)(vpb->index);
		for (sint32 i = 0; i < 16; i++)
			internal->adpcmData.coef[i] = adpcm->a[i];
		internal->adpcmData.gain = adpcm->gain;
		internal->adpcmData.scale = adpcm->scale;
		oracle::AXSetSyncFlag(vpb, AX_SYNCFLAG_ADPCMDATA);
		AXVoiceProtection_Acquire(vpb);
	}

	void AXSetVoiceAdpcmLoop(AXVPB* vpb, AXPBADPCMLOOP_t* adpcmLoop)
	{
		AXVPBInternal_t* internal = __AXVPBInternalVoiceArray + (sint32)vpb->index;
		internal->adpcmLoop.loopScale = adpcmLoop->loopScale;
		if (internal->voiceType == 0)
		{
			internal->adpcmLoop.loopYn1 = adpcmLoop->loopYn1;
			internal->adpcmLoop.loopYn2 = adpcmLoop->loopYn2;
		}
		oracle::AXSetSyncFlag(vpb, AX_SYNCFLAG_ADPCMLOOP);
		AXVoiceProtection_Acquire(vpb);
	}

	void AXSetVoiceSrc(AXVPB* vpb, AXPBSRC_t* src)
	{
		AXVPBInternal_t* internal = __AXVPBInternalVoiceArray + (sint32)vpb->index;
		internal->src.ratioHigh = src->ratioHigh;
		internal->src.ratioLow = src->ratioLow;
		internal->src.currentFrac = src->currentFrac;
		internal->src.historySamples[0] = src->historySamples[0];
		internal->src.historySamples[1] = src->historySamples[1];
		internal->src.historySamples[2] = src->historySamples[2];
		internal->src.historySamples[3] = src->historySamples[3];
		oracle::AXResetSyncFlag(vpb, AX_SYNCFLAG_SRCRATIO);
		oracle::AXSetSyncFlag(vpb, AX_SYNCFLAG_SRCDATA);
		AXVoiceProtection_Acquire(vpb);
	}

	void AXSetVoiceSrcType(AXVPB* vpb, uint32 srcType)
	{
		AXVPBInternal_t* internal = __AXVPBInternalVoiceArray + (sint32)vpb->index;
		if (srcType == AX_SRC_TYPE_NONE)
		{
			internal->srcFilterMode = _swapEndianU16(AX_FILTER_MODE_NONE);
		}
		else if (srcType == AX_SRC_TYPE_LINEAR)
		{
			internal->srcFilterMode = _swapEndianU16(AX_FILTER_MODE_LINEAR);
		}
		else if (srcType == AX_SRC_TYPE_LOWPASS1)
		{
			internal->srcFilterMode = _swapEndianU16(AX_FILTER_MODE_TAP);
			internal->srcTapFilter = _swapEndianU16(AX_FILTER_LOWPASS_8K);
		}
		else if (srcType == AX_SRC_TYPE_LOWPASS2)
		{
			internal->srcFilterMode = _swapEndianU16(AX_FILTER_MODE_TAP);
			internal->srcTapFilter = _swapEndianU16(AX_FILTER_LOWPASS_12K);
		}
		else if (srcType == AX_SRC_TYPE_LOWPASS3)
		{
			internal->srcFilterMode = _swapEndianU16(AX_FILTER_MODE_TAP);
			internal->srcTapFilter = _swapEndianU16(AX_FILTER_LOWPASS_16K);
		}
		else
		{
			cemuLog_log(LogType::Force, "oracle::AXSetVoiceSrcType(): Unsupported src type {}", srcType);
		}
		oracle::AXSetSyncFlag(vpb, AX_SYNCFLAG_SRCFILTER);
		AXVoiceProtection_Acquire(vpb);
	}

	sint32 AXSetVoiceSrcRatio(AXVPB* vpb, float ratio)
	{
		AXVPBInternal_t* internal = __AXVPBInternalVoiceArray + (sint32)vpb->index;
		ratio *= 65536.0f;
#ifdef CEMU_DEBUG_ASSERT
		if (ratio >= 4294967296.0f)
			assert_dbg();
#endif
		sint32 ratioI = (sint32)ratio;
		if (ratioI < 0)
			ratioI = 0;
		else if (ratioI > 0x80000)
			ratioI = 0x80000;

		uint16 ratioHigh = (uint16)(ratioI >> 16);
		uint16 ratioLow = (uint16)(ratioI & 0xFFFF);

		ratioHigh = _swapEndianU16(ratioHigh);
		ratioLow = _swapEndianU16(ratioLow);

		if (internal->src.ratioHigh != ratioHigh || internal->src.ratioLow != ratioLow)
		{
			internal->src.ratioHigh = ratioHigh;
			internal->src.ratioLow = ratioLow;
			oracle::AXSetSyncFlag(vpb, AX_SYNCFLAG_SRCRATIO);
			AXVoiceProtection_Acquire(vpb);
		}
		return 0;
	}

	void AXSetVoiceVe(AXVPB* vpb, AXPBVE* ve)
	{
		AXVPBInternal_t* internal = __AXVPBInternalVoiceArray + (sint32)vpb->index;
		internal->veVolume = ve->currentVolume;
		internal->veDelta = ve->currentDelta;
		oracle::AXSetSyncFlag(vpb, AX_SYNCFLAG_VE);
		AXVoiceProtection_Acquire(vpb);
	}

	void AXComputeLpfCoefs(uint32 freq, uint16be* a0, uint16be* b0)
	{
		// todo - verify algorithm
		float t1 = cos((float)freq / 32000.0f * 6.2831855f);
		float t2 = 2.0f - t1;
		t1 = (float)sqrt(t2 * t2 - 1.0f);
		t1 = t1 - t2;
		t1 = t1 * 32768.0f;
		t1 = -t1;
		uint32 r = (uint16)t1;
		*a0 = 0x7FFF - r;
		*b0 = r;
	}

	void AXSetVoiceLpf(AXVPB* vpb, AXPBLPF_t* lpf)
	{
		AXVPBInternal_t* internal = __AXVPBInternalVoiceArray + (sint32)vpb->index;
		internal->lpf.on = lpf->on;
		internal->lpf.yn1 = lpf->yn1;
		internal->lpf.a0 = lpf->a0;
		internal->lpf.b0 = lpf->b0;
		oracle::AXSetSyncFlag(vpb, AX_SYNCFLAG_LPFDATA);
		AXVoiceProtection_Acquire(vpb);
	}

	void AXSetVoiceLpfCoefs(AXVPB* vpb, uint16 a0, uint16 b0)
	{
		AXVPBInternal_t* internal = __AXVPBInternalVoiceArray + (sint32)vpb->index;
		internal->lpf.a0 = _swapEndianU16(a0);
		internal->lpf.b0 = _swapEndianU16(b0);
		oracle::AXSetSyncFlag(vpb, AX_SYNCFLAG_LPFCOEF);
		AXVoiceProtection_Acquire(vpb);
	}

	void AXSetVoiceBiquad(AXVPB* vpb, AXPBBIQUAD_t* biquad)
	{
		AXVPBInternal_t* internal = __AXVPBInternalVoiceArray + (sint32)vpb->index;
		internal->biquad.on = biquad->on;
		internal->biquad.xn1 = biquad->xn1;
		internal->biquad.xn2 = biquad->xn2;
		internal->biquad.yn1 = biquad->yn1;
		internal->biquad.yn2 = biquad->yn2;
		internal->biquad.b0 = biquad->b0;
		internal->biquad.b1 = biquad->b1;
		internal->biquad.b2 = biquad->b2;
		internal->biquad.a1 = biquad->a1;
		internal->biquad.a2 = biquad->a2;
		oracle::AXSetSyncFlag(vpb, AX_SYNCFLAG_BIQUADDATA);
		AXVoiceProtection_Acquire(vpb);
	}

	void AXSetVoiceBiquadCoefs(AXVPB* vpb, uint16 b0, uint16 b1, uint16 b2, uint16 a1, uint16 a2)
	{
		AXVPBInternal_t* internal = __AXVPBInternalVoiceArray + (sint32)vpb->index;
		internal->biquad.b0 = _swapEndianU16(b0);
		internal->biquad.b1 = _swapEndianU16(b1);
		internal->biquad.b2 = _swapEndianU16(b2);
		internal->biquad.a1 = _swapEndianU16(a1);
		internal->biquad.a2 = _swapEndianU16(a2);
		oracle::AXSetSyncFlag(vpb, AX_SYNCFLAG_BIQUADCOEF);
		AXVoiceProtection_Acquire(vpb);
	}

	void __AXSetVoiceAddr(AXVPB* vpb, axOffsetsInternal_t* voiceAddr)
	{
		sint32 voiceIndex = (sint32)(vpb->index);
		AXVPBInternal_t* internal = __AXVPBInternalVoiceArray + voiceIndex;
		memcpy(&internal->internalOffsets, voiceAddr, sizeof(axOffsetsInternal_t));
		uint16 format = _swapEndianU16(voiceAddr->format);
		if (format == AX_FORMAT_PCM8)
		{
			memset(&internal->adpcmData, 0x00, sizeof(axADPCMInternal_t));
			internal->adpcmData.gain = 0x100;
			oracle::AXSetSyncFlag(vpb, AX_SYNCFLAG_ADPCMDATA);
			oracle::AXResetSyncFlag(vpb, AX_SYNCFLAG_LOOPFLAG | AX_SYNCFLAG_LOOPOFFSET | AX_SYNCFLAG_ENDOFFSET | AX_SYNCFLAG_CURRENTOFFSET);
			oracle::AXSetSyncFlag(vpb, AX_SYNCFLAG_OFFSETS);
			AXVoiceProtection_Acquire(vpb);
		}
		else if (format == AX_FORMAT_PCM16)
		{
			memset(&internal->adpcmData, 0x00, sizeof(axADPCMInternal_t));
			internal->adpcmData.gain = 0x800;
			oracle::AXSetSyncFlag(vpb, AX_SYNCFLAG_ADPCMDATA);
			oracle::AXResetSyncFlag(vpb, AX_SYNCFLAG_LOOPFLAG | AX_SYNCFLAG_LOOPOFFSET | AX_SYNCFLAG_ENDOFFSET | AX_SYNCFLAG_CURRENTOFFSET);
			oracle::AXSetSyncFlag(vpb, AX_SYNCFLAG_OFFSETS);
			AXVoiceProtection_Acquire(vpb);
		}
		else if (format == AX_FORMAT_ADPCM)
		{
			// .adpcmData is left intact
			oracle::AXResetSyncFlag(vpb, AX_SYNCFLAG_LOOPFLAG | AX_SYNCFLAG_LOOPOFFSET | AX_SYNCFLAG_ENDOFFSET | AX_SYNCFLAG_CURRENTOFFSET);
			oracle::AXSetSyncFlag(vpb, AX_SYNCFLAG_OFFSETS);
			AXVoiceProtection_Acquire(vpb);
		}
		else
		{
			cemu_assert_debug(false);
		}
	}

	void AXSetVoiceOffsets(AXVPB* vpb, AXPBOFFSET_t* pbOffset)
	{
		cemuLog_log(LogType::SoundAPI, "oracle::AXSetVoiceOffsets() -> Format: {0:04x} Current: {1:08x} End: {2:08x} Loop: {3:08x}", _swapEndianU16(pbOffset->format), _swapEndianU32(pbOffset->currentOffset), _swapEndianU32(pbOffset->endOffset), _swapEndianU32(pbOffset->loopOffset));
		MPTR sampleBase = _swapEndianU32(pbOffset->samples);
		if (sampleBase == MPTR_NULL)
		{
			cemuLog_log(LogType::Force, "oracle::AXSetVoiceOffsets(): Invalid sample address");
			cemu_assert_debug(false);
			return;
		}
		memcpy(&vpb->offsets, pbOffset, sizeof(AXPBOFFSET_t));
		sampleBase = memory_virtualToPhysical(sampleBase);
		uint16 format = _swapEndianU16(pbOffset->format);

		axOffsetsInternal_t voiceAddr;
		if (format == AX_FORMAT_PCM8)
		{
			uint32 loopOffsetPtr = sampleBase + _swapEndianU32(pbOffset->loopOffset);
			uint32 endOffsetPtr = sampleBase + _swapEndianU32(pbOffset->endOffset);
			uint32 currentOffsetPtr = sampleBase + _swapEndianU32(pbOffset->currentOffset);
			voiceAddr.format = _swapEndianU16(pbOffset->format);
			voiceAddr.loopFlag = _swapEndianU16(pbOffset->loopFlag);
			voiceAddr.loopOffsetPtrHigh = (loopOffsetPtr >> 16) & 0x1FFF;
			voiceAddr.loopOffsetPtrLow = loopOffsetPtr & 0xFFFF;
			voiceAddr.endOffsetPtrHigh = (endOffsetPtr >> 16) & 0x1FFF;
			voiceAddr.endOffsetPtrLow = endOffsetPtr & 0xFFFF;
			voiceAddr.currentOffsetPtrHigh = (currentOffsetPtr >> 16) & 0x1FFF;
			voiceAddr.currentOffsetPtrLow = currentOffsetPtr & 0xFFFF;
			voiceAddr.ptrHighExtension = (currentOffsetPtr >> 29);
			// convert to big endian
			voiceAddr.format = _swapEndianU16(voiceAddr.format);
			voiceAddr.loopFlag = _swapEndianU16(voiceAddr.loopFlag);
			voiceAddr.loopOffsetPtrHigh = _swapEndianU16(voiceAddr.loopOffsetPtrHigh);
			voiceAddr.loopOffsetPtrLow = _swapEndianU16(voiceAddr.loopOffsetPtrLow);
			voiceAddr.endOffsetPtrHigh = _swapEndianU16(voiceAddr.endOffsetPtrHigh);
			voiceAddr.endOffsetPtrLow = _swapEndianU16(voiceAddr.endOffsetPtrLow);
			voiceAddr.currentOffsetPtrHigh = _swapEndianU16(voiceAddr.currentOffsetPtrHigh);
			voiceAddr.currentOffsetPtrLow = _swapEndianU16(voiceAddr.currentOffsetPtrLow);
			voiceAddr.ptrHighExtension = _swapEndianU16(voiceAddr.ptrHighExtension);
			oracle::__AXSetVoiceAddr(vpb, &voiceAddr);
		}
		else if (format == AX_FORMAT_PCM16)
		{
			uint32 loopOffsetPtr = sampleBase / 2 + _swapEndianU32(pbOffset->loopOffset);
			uint32 endOffsetPtr = sampleBase / 2 + _swapEndianU32(pbOffset->endOffset);
			uint32 currentOffset = _swapEndianU32(pbOffset->currentOffset);
			uint32 currentOffsetPtr = sampleBase / 2 + currentOffset;
			voiceAddr.format = _swapEndianU16(pbOffset->format);
			voiceAddr.loopFlag = _swapEndianU16(pbOffset->loopFlag);
			voiceAddr.loopOffsetPtrHigh = (loopOffsetPtr >> 16) & 0x0FFF;
			voiceAddr.loopOffsetPtrLow = loopOffsetPtr & 0xFFFF;
			voiceAddr.endOffsetPtrHigh = (endOffsetPtr >> 16) & 0x0FFF;
			voiceAddr.endOffsetPtrLow = endOffsetPtr & 0xFFFF;
			voiceAddr.currentOffsetPtrHigh = (currentOffsetPtr >> 16) & 0x0FFF;
			voiceAddr.currentOffsetPtrLow = currentOffsetPtr & 0xFFFF;
			voiceAddr.ptrHighExtension = ((sampleBase + currentOffset * 2) >> 29);
			// convert to big endian
			voiceAddr.format = _swapEndianU16(voiceAddr.format);
			voiceAddr.loopFlag = _swapEndianU16(voiceAddr.loopFlag);
			voiceAddr.loopOffsetPtrHigh = _swapEndianU16(voiceAddr.loopOffsetPtrHigh);
			voiceAddr.loopOffsetPtrLow = _swapEndianU16(voiceAddr.loopOffsetPtrLow);
			voiceAddr.endOffsetPtrHigh = _swapEndianU16(voiceAddr.endOffsetPtrHigh);
			voiceAddr.endOffsetPtrLow = _swapEndianU16(voiceAddr.endOffsetPtrLow);
			voiceAddr.currentOffsetPtrHigh = _swapEndianU16(voiceAddr.currentOffsetPtrHigh);
			voiceAddr.currentOffsetPtrLow = _swapEndianU16(voiceAddr.currentOffsetPtrLow);
			voiceAddr.ptrHighExtension = _swapEndianU16(voiceAddr.ptrHighExtension);
			oracle::__AXSetVoiceAddr(vpb, &voiceAddr);
		}
		else if (format == AX_FORMAT_ADPCM)
		{
			uint32 loopOffsetPtr = sampleBase * 2 + _swapEndianU32(pbOffset->loopOffset);
			uint32 endOffsetPtr = sampleBase * 2 + _swapEndianU32(pbOffset->endOffset);
			uint32 currentOffset = _swapEndianU32(pbOffset->currentOffset);
			uint32 currentOffsetPtr = sampleBase * 2 + currentOffset;
			voiceAddr.format = _swapEndianU16(pbOffset->format);
			voiceAddr.loopFlag = _swapEndianU16(pbOffset->loopFlag);
			voiceAddr.loopOffsetPtrHigh = (loopOffsetPtr >> 16) & 0x3FFF;
			voiceAddr.loopOffsetPtrLow = loopOffsetPtr & 0xFFFF;
			voiceAddr.endOffsetPtrHigh = (endOffsetPtr >> 16) & 0x3FFF;
			voiceAddr.endOffsetPtrLow = endOffsetPtr & 0xFFFF;
			voiceAddr.currentOffsetPtrHigh = (currentOffsetPtr >> 16) & 0x3FFF;
			voiceAddr.currentOffsetPtrLow = currentOffsetPtr & 0xFFFF;
			voiceAddr.ptrHighExtension = ((sampleBase + currentOffset / 2) >> 29);
			// convert to big endian
			voiceAddr.format = _swapEndianU16(voiceAddr.format);
			voiceAddr.loopFlag = _swapEndianU16(voiceAddr.loopFlag);
			voiceAddr.loopOffsetPtrHigh = _swapEndianU16(voiceAddr.loopOffsetPtrHigh);
			voiceAddr.loopOffsetPtrLow = _swapEndianU16(voiceAddr.loopOffsetPtrLow);
			voiceAddr.endOffsetPtrHigh = _swapEndianU16(voiceAddr.endOffsetPtrHigh);
			voiceAddr.endOffsetPtrLow = _swapEndianU16(voiceAddr.endOffsetPtrLow);
			voiceAddr.currentOffsetPtrHigh = _swapEndianU16(voiceAddr.currentOffsetPtrHigh);
			voiceAddr.currentOffsetPtrLow = _swapEndianU16(voiceAddr.currentOffsetPtrLow);
			voiceAddr.ptrHighExtension = _swapEndianU16(voiceAddr.ptrHighExtension);
			oracle::__AXSetVoiceAddr(vpb, &voiceAddr);
		}
		else
		{
			cemu_assert_debug(false);
		}
	}

	void AXSetVoiceOffsetsEx(AXVPB* vpb, AXPBOFFSET_t* pbOffset, void* sampleBase)
	{
		// used by F1 Racing
		cemu_assert(vpb != NULL && sampleBase != MPTR_NULL);

		AXPBOFFSET_t tmpOffsets = *pbOffset;
		tmpOffsets.samples = _swapEndianU32(memory_getVirtualOffsetFromPointer(sampleBase));
		oracle::AXSetVoiceOffsets(vpb, &tmpOffsets);
	}

	void AXSetVoiceSamplesAddr(AXVPB* vpb, void* sampleBase)
	{
		vpb->offsets.samples = _swapEndianU32(memory_getVirtualOffsetFromPointer(sampleBase));
		oracle::AXGetVoiceOffsets(vpb, &vpb->offsets);
	}

	void AXGetVoiceOffsets(AXVPB* vpb, AXPBOFFSET_t* pbOffset)
	{
		AXVPBInternal_t* internal = __AXVPBInternalVoiceArray + (sint32)vpb->index;

		memcpy(pbOffset, &vpb->offsets, sizeof(AXPBOFFSET_t));
		MPTR sampleBase = _swapEndianU32(vpb->offsets.samples);
		sampleBase = memory_virtualToPhysical(sampleBase);
		uint16 format = _swapEndianU16(pbOffset->format);
		uint32 loopOffsetPtrLow = _swapEndianU16(internal->internalOffsets.loopOffsetPtrLow);
		uint32 loopOffsetPtrHigh = _swapEndianU16(internal->internalOffsets.loopOffsetPtrHigh);
		uint32 endOffsetPtrLow = _swapEndianU16(internal->internalOffsets.endOffsetPtrLow);
		uint32 endOffsetPtrHigh = _swapEndianU16(internal->internalOffsets.endOffsetPtrHigh);
		uint32 currentOffsetPtrLow = _swapEndianU16(internal->internalOffsets.currentOffsetPtrLow);
		uint32 currentOffsetPtrHigh = _swapEndianU16(internal->internalOffsets.currentOffsetPtrHigh);
		uint32 ptrHighExtension = _swapEndianU16(internal->internalOffsets.ptrHighExtension);

		if (format == AX_FORMAT_PCM8)
		{
			uint32 loopOffset = (loopOffsetPtrLow | (loopOffsetPtrHigh << 16) | (ptrHighExtension << 29)) - sampleBase;
			uint32 endOffset = (endOffsetPtrLow | (endOffsetPtrHigh << 16) | (ptrHighExtension << 29)) - sampleBase;
			uint32 currentOffset = (currentOffsetPtrLow | (currentOffsetPtrHigh << 16) | (ptrHighExtension << 29)) - sampleBase;

			pbOffset->loopOffset = _swapEndianU32(loopOffset);
			pbOffset->endOffset = _swapEndianU32(endOffset);
			pbOffset->currentOffset = _swapEndianU32(currentOffset);
		}
		else if (format == AX_FORMAT_PCM16)
		{
			uint32 loopOffset = (loopOffsetPtrLow | (loopOffsetPtrHigh << 16) | ((ptrHighExtension << 29) / 2)) - sampleBase / 2;
			uint32 endOffset = (endOffsetPtrLow | (endOffsetPtrHigh << 16) | ((ptrHighExtension << 29) / 2)) - sampleBase / 2;
			uint32 currentOffset = (currentOffsetPtrLow | (currentOffsetPtrHigh << 16) | ((ptrHighExtension << 29) / 2)) - sampleBase / 2;

			pbOffset->loopOffset = _swapEndianU32(loopOffset);
			pbOffset->endOffset = _swapEndianU32(endOffset);
			pbOffset->currentOffset = _swapEndianU32(currentOffset);
		}
		else if (format == AX_FORMAT_ADPCM)
		{
			uint32 loopOffset = (loopOffsetPtrLow | (loopOffsetPtrHigh << 16) | ((ptrHighExtension << 29) * 2)) - sampleBase * 2;
			uint32 endOffset = (endOffsetPtrLow | (endOffsetPtrHigh << 16) | ((ptrHighExtension << 29) * 2)) - sampleBase * 2;
			uint32 currentOffset = (currentOffsetPtrLow | (currentOffsetPtrHigh << 16) | ((ptrHighExtension << 29) * 2)) - sampleBase * 2;

			pbOffset->loopOffset = _swapEndianU32(loopOffset);
			pbOffset->endOffset = _swapEndianU32(endOffset);
			pbOffset->currentOffset = _swapEndianU32(currentOffset);
		}
		else
		{
			cemu_assert_debug(false);
		}
		cemuLog_log(LogType::SoundAPI, "Retrieved voice offsets for voice {:08x} - base {:08x} current {:08x} loopFlag {:04x} loop {:08x} end {:08x}", memory_getVirtualOffsetFromPointer(vpb), _swapEndianU32(pbOffset->samples), _swapEndianU32(pbOffset->currentOffset), _swapEndianU16(pbOffset->loopFlag), _swapEndianU32(pbOffset->loopOffset), _swapEndianU32(pbOffset->endOffset));
	}

	void AXGetVoiceOffsetsEx(AXVPB* vpb, AXPBOFFSET_t* pbOffset, MPTR sampleBase)
	{
		cemu_assert(vpb != NULL && sampleBase != MPTR_NULL);

		vpb->offsets.samples = _swapEndianU32(sampleBase);
		oracle::AXGetVoiceOffsets(vpb, pbOffset);
		memcpy(&vpb->offsets, pbOffset, sizeof(AXPBOFFSET_t));
	}

	void AXSetVoiceCurrentOffset(AXVPB* vpb, uint32 currentOffset)
	{
		// untested
		AXVPBInternal_t* internal = __AXVPBInternalVoiceArray + (sint32)(vpb->index);
		MPTR sampleBase = memory_virtualToPhysical(_swapEndianU32(vpb->offsets.samples));
		vpb->offsets.currentOffset = _swapEndianU32(currentOffset);
		uint16 voiceFormat = _swapEndianU16(internal->internalOffsets.format);
		uint32 currentOffsetPtr;
		sampleBase &= 0x1FFFFFFF;
		if (voiceFormat == AX_FORMAT_PCM8)
		{
			// calculate offset (in bytes)
			currentOffsetPtr = sampleBase + currentOffset;
		}
		else if (voiceFormat == AX_FORMAT_PCM16)
		{
			// calculate offset (in shorts)
			currentOffsetPtr = sampleBase / 2 + currentOffset;
		}
		else if (voiceFormat == AX_FORMAT_ADPCM)
		{
			// calculate offset (in nibbles)
			currentOffsetPtr = sampleBase * 2 + currentOffset;
		}
		else
		{
			cemu_assert_debug(false);
		}
		internal->internalOffsets.currentOffsetPtrHigh = _swapEndianU16(currentOffsetPtr >> 16);
		internal->internalOffsets.currentOffsetPtrLow = _swapEndianU16(currentOffsetPtr & 0xFFFF);
		oracle::AXSetSyncFlag(vpb, AX_SYNCFLAG_CURRENTOFFSET);
		AXVoiceProtection_Acquire(vpb);
	}

	void AXSetVoiceLoopOffset(AXVPB* vpb, uint32 loopOffset)
	{
		AXVPBInternal_t* internal = __AXVPBInternalVoiceArray + (sint32)(vpb->index);
		MPTR sampleBase = memory_virtualToPhysical(_swapEndianU32(vpb->offsets.samples));
		vpb->offsets.loopOffset = _swapEndianU32(loopOffset);
		uint16 voiceFormat = _swapEndianU16(internal->internalOffsets.format);
		uint32 loopOffsetPtr;
		sampleBase &= 0x1FFFFFFF;
		if (voiceFormat == AX_FORMAT_PCM8)
		{
			// calculate offset (in bytes)
			loopOffsetPtr = sampleBase + loopOffset;
		}
		else if (voiceFormat == AX_FORMAT_PCM16)
		{
			// calculate offset (in shorts)
			loopOffsetPtr = sampleBase / 2 + loopOffset;
		}
		else if (voiceFormat == AX_FORMAT_ADPCM)
		{
			// calculate offset (in nibbles)
			loopOffsetPtr = sampleBase * 2 + loopOffset;
		}
		else
		{
			cemu_assert_debug(false);
		}
		internal->internalOffsets.loopOffsetPtrHigh = _swapEndianU16(loopOffsetPtr >> 16);
		internal->internalOffsets.loopOffsetPtrLow = _swapEndianU16(loopOffsetPtr & 0xFFFF);
		oracle::AXSetSyncFlag(vpb, AX_SYNCFLAG_LOOPOFFSET);
		AXVoiceProtection_Acquire(vpb);
	}

	void AXSetVoiceEndOffset(AXVPB* vpb, uint32 endOffset)
	{
		// untested
		AXVPBInternal_t* internal = __AXVPBInternalVoiceArray + (sint32)(vpb->index);
		MPTR sampleBase = memory_virtualToPhysical(_swapEndianU32(vpb->offsets.samples));
		vpb->offsets.endOffset = _swapEndianU32(endOffset);
		uint16 voiceFormat = _swapEndianU16(internal->internalOffsets.format);
		uint32 endOffsetPtr;
		sampleBase &= 0x1FFFFFFF;
		if (voiceFormat == AX_FORMAT_PCM8)
		{
			// calculate offset (in bytes)
			endOffsetPtr = sampleBase + endOffset;
		}
		else if (voiceFormat == AX_FORMAT_PCM16)
		{
			// calculate offset (in shorts)
			endOffsetPtr = sampleBase / 2 + endOffset;
		}
		else if (voiceFormat == AX_FORMAT_ADPCM)
		{
			// calculate offset (in nibbles)
			endOffsetPtr = sampleBase * 2 + endOffset;
		}
		else
		{
			cemu_assert_debug(false);
		}
		internal->internalOffsets.endOffsetPtrHigh = _swapEndianU16(endOffsetPtr >> 16);
		internal->internalOffsets.endOffsetPtrLow = _swapEndianU16(endOffsetPtr & 0xFFFF);
		oracle::AXSetSyncFlag(vpb, AX_SYNCFLAG_ENDOFFSET);
		AXVoiceProtection_Acquire(vpb);
	}

	void AXSetVoiceCurrentOffsetEx(AXVPB* vpb, uint32 currentOffset, MPTR sampleBase)
	{
		cemu_assert(vpb != NULL && sampleBase != MPTR_NULL);
		AXPBOFFSET_t pbOffset;
		vpb->offsets.samples = _swapEndianU32(sampleBase);
		oracle::AXGetVoiceOffsets(vpb, &pbOffset);
		oracle::AXSetVoiceCurrentOffset(vpb, currentOffset);
	}

	void AXSetVoiceLoopOffsetEx(AXVPB* vpb, uint32 loopOffset, MPTR sampleBase)
	{
		cemu_assert(vpb != NULL && sampleBase != MPTR_NULL);
		AXPBOFFSET_t pbOffset;
		vpb->offsets.samples = _swapEndianU32(sampleBase);
		oracle::AXGetVoiceOffsets(vpb, &pbOffset);
		oracle::AXSetVoiceLoopOffset(vpb, loopOffset);
	}

	void AXSetVoiceEndOffsetEx(AXVPB* vpb, uint32 endOffset, MPTR sampleBase)
	{
		cemu_assert(vpb != NULL && sampleBase != MPTR_NULL);
		AXPBOFFSET_t pbOffset;
		vpb->offsets.samples = _swapEndianU32(sampleBase);
		oracle::AXGetVoiceOffsets(vpb, &pbOffset);
		oracle::AXSetVoiceEndOffset(vpb, endOffset);
	}

	uint32 AXGetVoiceCurrentOffsetEx(AXVPB* vpb, MPTR sampleBase)
	{
		cemu_assert(vpb != NULL && sampleBase != MPTR_NULL);
		AXPBOFFSET_t pbOffset;
		oracle::AXGetVoiceOffsetsEx(vpb, &pbOffset, sampleBase);
		return _swapEndianU32(pbOffset.currentOffset);
	}

	void AXSetVoiceLoop(AXVPB* vpb, uint16 loopState)
	{
		AXVPBInternal_t* internal = __AXVPBInternalVoiceArray + (sint32)(vpb->index);
		vpb->offsets.loopFlag = _swapEndianU16(loopState);
		internal->internalOffsets.loopFlag = _swapEndianU16(loopState);
		oracle::AXSetSyncFlag(vpb, AX_SYNCFLAG_LOOPFLAG);
		AXVoiceProtection_Acquire(vpb);
	}

	uint32 vpbLoopTracker_loopCount[AX_MAX_VOICES];
	uint32 vpbLoopTracker_prevCurrentOffset[AX_MAX_VOICES];

	void AXResetVoiceLoopCount(AXVPB* vpb)
	{
		if (!vpb)
			return;
		uint32 voiceIndex = vpb->index;
		vpbLoopTracker_loopCount[voiceIndex] = 0;
		vpbLoopTracker_prevCurrentOffset[voiceIndex] = 0;
	}

	sint32 AXGetVoiceLoopCount(AXVPB* vpb)
	{
		if (!vpb)
			return 0;
		uint32 voiceIndex = vpb->index;
		AXVPBInternal_t* internal = __AXVPBInternalVoiceArray + voiceIndex;

		uint32 loopOffset = internal->internalOffsets.GetLoopOffset32();
		uint32 endOffset = internal->internalOffsets.GetEndOffset32();
		uint32 currentOffset = internal->internalOffsets.GetCurrentOffset32();

		uint32 srcRatio;
		if (_swapEndianU16(internal->srcFilterMode) == AX_FILTER_MODE_NONE) // the test's: the C++ compared the big-endian field
			srcRatio = 0x10000;
		else
			srcRatio = internal->src.GetSrcRatio32();

		uint32 loopLength = 0;
		if (srcRatio != 0)
			loopLength = ((endOffset - loopOffset) * 0x10000) / srcRatio;

		uint32 prevCurrentOffset = vpbLoopTracker_prevCurrentOffset[voiceIndex];
		uint32 voiceSamplesPerFrame = AXGetInputSamplesPerFrame();

		if (loopOffset < endOffset && srcRatio != 0 && loopLength <= voiceSamplesPerFrame)
		{
			// handle loops shorter than one frame
			uint32 loopsInFrame = ((prevCurrentOffset - loopOffset) + voiceSamplesPerFrame) / loopLength;
			vpbLoopTracker_loopCount[voiceIndex] += loopsInFrame;
		}
		else // loopOffset >= endOffset
		{
			if (prevCurrentOffset <= endOffset) // loop could only happen if playback cursor was before end
			{
				if (loopOffset > endOffset && currentOffset >= loopOffset)
					vpbLoopTracker_loopCount[voiceIndex]++;
				else if (currentOffset < prevCurrentOffset && currentOffset >= loopOffset)
					vpbLoopTracker_loopCount[voiceIndex]++;
			}
		}
		vpbLoopTracker_prevCurrentOffset[voiceIndex] = currentOffset;
		return vpbLoopTracker_loopCount[voiceIndex];
	}
