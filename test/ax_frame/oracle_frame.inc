	sint32 AXSetDeviceRemixMatrix(sint32 deviceId, uint32 inputChannelCount, uint32 outputChannelCount, const MEMPTR<float32be>& matrix)
	{
		// validate parameters
		if (deviceId == AX_DEV_TV)
		{
			if(inputChannelCount > AX_TV_CHANNEL_COUNT)
			{
				cemuLog_log(LogType::APIErrors, "AXSetDeviceRemixMatrix: Input channel count must be smaller or equal to 6 for TV device");
				return -7;
			}
			if(outputChannelCount != 1 && outputChannelCount != 2 && outputChannelCount != 6)
			{
				// seems like Watch Dogs uses 4 as outputChannelCount for some reason?
				cemuLog_log(LogType::APIErrors, "AXSetDeviceRemixMatrix: Output channel count must be 1, 2 or 6 for TV device");
				return -8;
			}
		}
		else if (deviceId == AX_DEV_DRC)
		{
			if(inputChannelCount > AX_DRC_CHANNEL_COUNT)
			{
				cemuLog_log(LogType::APIErrors, "AXSetDeviceRemixMatrix: Input channel count must be smaller or equal to 4 for DRC device");
				return -7;
			}
			if(outputChannelCount != 1 && outputChannelCount != 2 && outputChannelCount != 4)
			{
				cemuLog_log(LogType::APIErrors, "AXSetDeviceRemixMatrix: Output channel count must be 1, 2 or 4 for DRC device");
				return -8;
			}
		}
		else
		{
			cemuLog_log(LogType::APIErrors, "AXSetDeviceRemixMatrix: Only TV (0) and DRC (1) device are supported");
			return -1;
		}
		auto matrices = g_remix_matrices.GetPtr();

		// test if we already have an entry and just need to update the matrix data
		for (uint32 i = 0; i < g_remix_matrices.GetCount(); ++i)
		{
			if (g_remix_matrices[i].deviceEntry[deviceId].channelIn == inputChannelCount && g_remix_matrices[i].deviceEntry[deviceId].channelOut == outputChannelCount)
			{
				g_remix_matrices[i].deviceEntry[deviceId].matrix = matrix;
				return 0;
			}
		}

		// add new entry
		for (uint32 i = 0; i < g_remix_matrices.GetCount(); ++i)
		{
			if (g_remix_matrices[i].deviceEntry[deviceId].channelIn == 0 && g_remix_matrices[i].deviceEntry[deviceId].channelOut == 0)
			{
				g_remix_matrices[i].deviceEntry[deviceId].channelIn = inputChannelCount;
				g_remix_matrices[i].deviceEntry[deviceId].channelOut = outputChannelCount;
				g_remix_matrices[i].deviceEntry[deviceId].matrix = matrix;
				return 0;
			}
		}

		return -9;
	}

	sint32 AXGetDeviceRemixMatrix(uint32 deviceId, uint32 inputChannelCount, uint32 outputChannelCount, MEMPTR<MEMPTR<float32be>>& matrix)
	{
		// validate parameters
		if (deviceId == AX_DEV_TV)
		{
			cemu_assert(inputChannelCount <= AX_TV_CHANNEL_COUNT);
			cemu_assert(outputChannelCount == 2 || outputChannelCount == 6);
		}
		else if (deviceId == AX_DEV_DRC)
		{
			cemu_assert(inputChannelCount <= AX_DRC_CHANNEL_COUNT);
			cemu_assert(outputChannelCount == 1 || outputChannelCount == 2);
		}
		else if (deviceId == AX_DEV_RMT)
		{
			cemu_assert(false);
		}
		else
			return -1;

		for (uint32 i = 0; i < g_remix_matrices.GetCount(); ++i)
		{
			if (g_remix_matrices[i].deviceEntry[deviceId].channelIn == inputChannelCount && g_remix_matrices[i].deviceEntry[deviceId].channelOut == outputChannelCount)
			{
				*matrix = g_remix_matrices[i].deviceEntry[deviceId].matrix;
				return 0;
			}
		}
		return -10;
	}

	sint32 AXUpsampleLinear32To48(sint32* inputBuffer, sint32* outputBuffer, sint32* sampleHistory, sint32 sampleCount, bool shiftSamples, sint32 channelCount)
	{
		if (shiftSamples)
		{
			for (sint32 c = 0; c < channelCount; c++)
			{
				float samplePrev = (float)sampleHistory[c];
				for (sint32 i = 0; i < sampleCount; i += 2)
				{
					float sample0 = (float)_swapEndianS32(inputBuffer[0]);
					float sample1 = (float)_swapEndianS32(inputBuffer[1]);

					inputBuffer += 2;
					float s0 = samplePrev * 0.66666669f + sample0 * 0.33333331f;
					float s1 = sample0;
					float s2 = sample1 * 0.66666669f + sample0 * 0.33333331f;
					outputBuffer[0] = _swapEndianS32(((sint32)s0) >> 8);
					outputBuffer[1] = _swapEndianS32(((sint32)s1) >> 8);
					outputBuffer[2] = _swapEndianS32(((sint32)s2) >> 8);
					outputBuffer += 3;
					samplePrev = sample1;
				}
				sampleHistory[c] = (sint32)samplePrev;
			}
		}
		else
		{
			for (sint32 c = 0; c < channelCount; c++)
			{
				float samplePrev = (float)sampleHistory[c];
				for (sint32 i = 0; i < sampleCount; i += 2)
				{
					float sample0 = (float)_swapEndianS32(inputBuffer[0]);
					float sample1 = (float)_swapEndianS32(inputBuffer[1]);
					inputBuffer += 2;
					float s0 = samplePrev * 0.66666669f + sample0 * 0.33333331f;
					float s1 = sample0;
					float s2 = sample1 * 0.66666669f + sample0 * 0.33333331f;
					outputBuffer[0] = _swapEndianS32(((sint32)s0));
					outputBuffer[1] = _swapEndianS32(((sint32)s1));
					outputBuffer[2] = _swapEndianS32(((sint32)s2));
					outputBuffer += 3;
					samplePrev = sample1;
				}
				sampleHistory[c] = (sint32)samplePrev;
			}
		}
		return (sampleCount / 2) * 3;
	}

	void AXTransferSamples(sint32* input, sint32* output, sint32 count, bool shiftSamples)
	{
		if (shiftSamples)
		{
			for (sint32 i = 0; i < count; i++)
			{
				sint32 s = _swapEndianS32(input[i]);
				s >>= 8;
				output[i] = _swapEndianS32(s);
			}
		}
		else
		{
			for (sint32 i = 0; i < count; i++)
				output[i] = input[i];
		}
	}

	void AXIst_SyncSingleVPB(AXVPB* vpb)
	{
		uint32 index = vpb->index;
		uint32 sync = vpb->sync;
		AXVPBInternal_t* internalVPB = __AXVPBInternalVoiceArray + index;
		AXVPBInternal_t* internalShadowCopy = __AXVPBInternalVoiceShadowCopyArrayPtr + index;

		// shadow copy -> internal data
		internalShadowCopy->nextAddrHigh = internalVPB->nextAddrHigh;
		internalShadowCopy->nextAddrLow = internalVPB->nextAddrLow;
		if (internalVPB->nextToProcess != nullptr)
			internalShadowCopy->nextToProcess = __AXVPBInternalVoiceShadowCopyArrayPtr + (sint32)internalVPB->nextToProcess->index;
		else
			internalShadowCopy->nextToProcess = nullptr;

		internalShadowCopy->mixerSelect = internalVPB->mixerSelect;

		internalShadowCopy->ukn2A2 = internalVPB->ukn2A2;

		internalShadowCopy->reserved296 = internalVPB->reserved296;
		internalShadowCopy->reserved298 = internalVPB->reserved298;
		internalShadowCopy->reserved29A = internalVPB->reserved29A;
		internalShadowCopy->reserved29C = internalVPB->reserved29C;
		internalShadowCopy->reserved29E = internalVPB->reserved29E;

		// sync current playback state
		if ((sync&AX_SYNCFLAG_PLAYBACKSTATE) == 0)
		{
			uint32 playbackState = _swapEndianU16(internalShadowCopy->playbackState);
			vpb->playbackState = playbackState;
			internalVPB->playbackState = _swapEndianU16(playbackState);
		}
		// sync current offset
		if ((sync&(AX_SYNCFLAG_CURRENTOFFSET | AX_SYNCFLAG_OFFSETS)) == 0)
		{
			internalVPB->internalOffsets.currentOffsetPtrHigh = internalShadowCopy->internalOffsets.currentOffsetPtrHigh;
			internalVPB->internalOffsets.currentOffsetPtrLow = internalShadowCopy->internalOffsets.currentOffsetPtrLow;
		}
		// sync volume
		if ((sync&AX_SYNCFLAG_VE) == 0)
		{
			internalVPB->veVolume = internalShadowCopy->veVolume;
		}
		// sync adpcm data
		if ((sync&AX_SYNCFLAG_ADPCMDATA) == 0)
		{
			for (sint32 i = 0; i < 16; i++)
				internalVPB->adpcmData.coef[i] = internalShadowCopy->adpcmData.coef[i];
			internalVPB->adpcmData.gain = internalShadowCopy->adpcmData.gain;
			internalVPB->adpcmData.scale = internalShadowCopy->adpcmData.scale;
			internalVPB->adpcmData.yn1 = internalShadowCopy->adpcmData.yn1;
			internalVPB->adpcmData.yn2 = internalShadowCopy->adpcmData.yn2;
		}
		// sync src data
		if ((sync&AX_SYNCFLAG_SRCDATA) == 0)
		{
			internalVPB->src.currentFrac = internalShadowCopy->src.currentFrac;
			internalVPB->src.historySamples[0] = internalShadowCopy->src.historySamples[0];
			internalVPB->src.historySamples[1] = internalShadowCopy->src.historySamples[1];
			internalVPB->src.historySamples[2] = internalShadowCopy->src.historySamples[2];
			internalVPB->src.historySamples[3] = internalShadowCopy->src.historySamples[3];
		}
		if (oracle::AXVoiceProtection_IsProtectedByAnyThread(vpb))
		{
			// if voice is currently protected, dont sync remaining flags
			return;
		}
		// internal data -> shadow copy
		// sync src type
		if ((sync&AX_SYNCFLAG_SRCFILTER) != 0)
		{
			internalShadowCopy->srcFilterMode = internalVPB->srcFilterMode;
			internalShadowCopy->srcTapFilter = internalVPB->srcTapFilter;
		}
		// Sync device mix
		if ((sync&AX_SYNCFLAG_DEVICEMIXMASK) != 0)
		{
			memcpy(internalShadowCopy->deviceMixMaskTV, internalVPB->deviceMixMaskTV, 8);
			memcpy(internalShadowCopy->deviceMixMaskDRC, internalVPB->deviceMixMaskDRC, 0x10);
			memcpy(internalShadowCopy->deviceMixMaskRMT, internalVPB->deviceMixMaskRMT, 0x20);
		}
		// sync device mix
		if ((sync & AX_SYNCFLAG_DEVICEMIX) != 0)
		{
			memcpy(internalShadowCopy->deviceMixTV, internalVPB->deviceMixTV, 0x60);
			memcpy(internalShadowCopy->deviceMixDRC, internalVPB->deviceMixDRC, 0x80);
			memcpy(internalShadowCopy->deviceMixRMT, internalVPB->deviceMixRMT, 0x40);
		}
		// sync playback state
		if ((sync&AX_SYNCFLAG_PLAYBACKSTATE) != 0)
		{
			internalShadowCopy->playbackState = internalVPB->playbackState;
		}
		// sync voice type
		if ((sync&AX_SYNCFLAG_VOICETYPE) != 0)
		{
			internalShadowCopy->voiceType = internalVPB->voiceType;
		}
		// itd
		if ((sync&AX_SYNCFLAG_ITD40) == 0)
		{
			if ((sync&AX_SYNCFLAG_ITD20) != 0)
			{
				//cemu_assert_debug(false); // sync PB itd
			}
		}
		else
		{
			// sync itd
			internalShadowCopy->reserved176_itdRelated = internalVPB->reserved176_itdRelated;
			internalShadowCopy->reserved178_itdRelated = internalVPB->reserved178_itdRelated;
		}
		// sync volume envelope
		// the part below could be incorrect (it seems strange that the delta flag overwrites the full ve flag? But PPC code looks like this)
		if ((sync&AX_SYNCFLAG_VEDELTA) != 0)
		{
			internalShadowCopy->veDelta = internalVPB->veDelta;
		}
		else if ((sync&AX_SYNCFLAG_VE) != 0)
		{
			internalShadowCopy->veVolume = internalVPB->veVolume;
			internalShadowCopy->veDelta = internalVPB->veDelta;
		}
		// sync offsets
		if ((sync&AX_SYNCFLAG_OFFSETS) != 0)
		{
			// sync entire offsets block
			memcpy(&internalShadowCopy->internalOffsets, &internalVPB->internalOffsets, sizeof(axOffsetsInternal_t));
		}
		else
		{
			// sync individual offset fields
			if ((sync&AX_SYNCFLAG_LOOPFLAG) != 0)
			{
				// sync loop flag
				internalShadowCopy->internalOffsets.loopFlag = internalVPB->internalOffsets.loopFlag;
			}
			if ((sync&AX_SYNCFLAG_LOOPOFFSET) != 0)
			{
				// sync loop offset
				internalShadowCopy->internalOffsets.loopOffsetPtrLow = internalVPB->internalOffsets.loopOffsetPtrLow;
				internalShadowCopy->internalOffsets.loopOffsetPtrHigh = internalVPB->internalOffsets.loopOffsetPtrHigh;
			}
			if ((sync&AX_SYNCFLAG_ENDOFFSET) != 0)
			{
				// sync end offset
				internalShadowCopy->internalOffsets.endOffsetPtrLow = internalVPB->internalOffsets.endOffsetPtrLow;
				internalShadowCopy->internalOffsets.endOffsetPtrHigh = internalVPB->internalOffsets.endOffsetPtrHigh;
			}
			if ((sync&AX_SYNCFLAG_CURRENTOFFSET) != 0)
			{
				// sync current offset
				internalShadowCopy->internalOffsets.currentOffsetPtrLow = internalVPB->internalOffsets.currentOffsetPtrLow;
				internalShadowCopy->internalOffsets.currentOffsetPtrHigh = internalVPB->internalOffsets.currentOffsetPtrHigh;
			}
		}
		if ((sync&AX_SYNCFLAG_ADPCMDATA) != 0)
		{
			// sync adpcm data
			for (sint32 i = 0; i < 16; i++)
				internalShadowCopy->adpcmData.coef[i] = internalVPB->adpcmData.coef[i];
			internalShadowCopy->adpcmData.gain = internalVPB->adpcmData.gain;
			internalShadowCopy->adpcmData.scale = internalVPB->adpcmData.scale;
		}
		if ((sync&AX_SYNCFLAG_SRCDATA) != 0)
		{
			// sync voice all src data
			internalShadowCopy->src.ratioHigh = internalVPB->src.ratioHigh;
			internalShadowCopy->src.ratioLow = internalVPB->src.ratioLow;
			internalShadowCopy->src.currentFrac = internalVPB->src.currentFrac;
			internalShadowCopy->src.historySamples[0] = internalVPB->src.historySamples[0];
			internalShadowCopy->src.historySamples[1] = internalVPB->src.historySamples[1];
			internalShadowCopy->src.historySamples[2] = internalVPB->src.historySamples[2];
			internalShadowCopy->src.historySamples[3] = internalVPB->src.historySamples[3];
		}
		else
		{
			if ((sync&AX_SYNCFLAG_SRCRATIO) != 0)
			{
				// sync voice src ratio
				internalShadowCopy->src.ratioHigh = internalVPB->src.ratioHigh;
				internalShadowCopy->src.ratioLow = internalVPB->src.ratioLow;
			}
		}
		if ((sync&AX_SYNCFLAG_ADPCMLOOP) != 0)
		{
			// sync voice adpcm loop
			internalShadowCopy->adpcmLoop.loopScale = internalVPB->adpcmLoop.loopScale;
			internalShadowCopy->adpcmLoop.loopYn1 = internalVPB->adpcmLoop.loopYn1;
			internalShadowCopy->adpcmLoop.loopYn2 = internalVPB->adpcmLoop.loopYn2;
		}
		if ((sync&AX_SYNCFLAG_LPFCOEF) != 0)
		{
			// sync lpf coef
			internalShadowCopy->lpf.a0 = internalVPB->lpf.a0;
			internalShadowCopy->lpf.b0 = internalVPB->lpf.b0;
		}
		else
		{
			if ((sync&AX_SYNCFLAG_LPFDATA) != 0)
			{
				// sync lpf
				internalShadowCopy->lpf.on = internalVPB->lpf.on;
				internalShadowCopy->lpf.yn1 = internalVPB->lpf.yn1;
				internalShadowCopy->lpf.a0 = internalVPB->lpf.a0;
				internalShadowCopy->lpf.b0 = internalVPB->lpf.b0;
			}
		}
		if ((sync&AX_SYNCFLAG_BIQUADCOEF) != 0)
		{
			// sync biquad coef
			internalShadowCopy->biquad.b0 = internalVPB->biquad.b0;
			internalShadowCopy->biquad.b1 = internalVPB->biquad.b1;
			internalShadowCopy->biquad.b2 = internalVPB->biquad.b2;
			internalShadowCopy->biquad.a1 = internalVPB->biquad.a1;
			internalShadowCopy->biquad.a2 = internalVPB->biquad.a2;
		}
		else if ((sync&AX_SYNCFLAG_BIQUADDATA) != 0)
		{
			// sync biquad
			internalShadowCopy->biquad.on = internalVPB->biquad.on;
			internalShadowCopy->biquad.xn1 = internalVPB->biquad.xn1;
			internalShadowCopy->biquad.xn2 = internalVPB->biquad.xn2;
			internalShadowCopy->biquad.yn1 = internalVPB->biquad.yn1;
			internalShadowCopy->biquad.yn2 = internalVPB->biquad.yn2;
			internalShadowCopy->biquad.b0 = internalVPB->biquad.b0;
			internalShadowCopy->biquad.b1 = internalVPB->biquad.b1;
			internalShadowCopy->biquad.b2 = internalVPB->biquad.b2;
			internalShadowCopy->biquad.a1 = internalVPB->biquad.a1;
			internalShadowCopy->biquad.a2 = internalVPB->biquad.a2;
		}
		if ((sync&AX_SYNCFLAG_VOICEREMOTEON) != 0)
		{
			// sync VoiceRmtOn (AXSetVoiceRmtOn)
			internalShadowCopy->reserved148_voiceRmtOn = internalVPB->reserved148_voiceRmtOn;
		}
		if ((sync&AX_SYNCFLAG_4000000) != 0)
		{
			// todo
		}
		if ((sync&AX_SYNCFLAG_8000000) != 0)
		{
			// todo
			// AXSetVoiceRmtSrc
		}
		// other flags todo: 0x10000000, 0x20000000, 0x40000000 for RmtIIR
	}

	void AXIst_ApplyDeviceRemix(sint32be* samples, float32be* matrix, sint32 inputChannelCount, sint32 outputChannelCount, sint32 sampleCount)
	{
		for (auto i = 0; i < sampleCount; ++i)
		{
			float tmp[6]{};
			for(auto j = 0; j < inputChannelCount; ++j)
			{
				tmp[j] = (float)samples[j * sampleCount + i];
			}

			float32be* mtx = matrix;
			int tmpOut[10]{};
			for(auto j = 0; j < outputChannelCount; ++j)
			{
				tmpOut[j] = 0;
				for (auto k = 0; k < inputChannelCount; ++k)
				{
					tmpOut[j] += (int)(tmp[k] * (*mtx));
					mtx++;
				}
			}

			for (auto j = 0; j < outputChannelCount; ++j)
			{
				samples[j * sampleCount + i] = tmpOut[j];
			}
		}
	}
