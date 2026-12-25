// Cemu's H264Dec.cpp as it was: its SPS reading for H264DECGetImageSize,
// its IDR check and H264DECCheckDecunitLength, unchanged (oracle_wrap.cpp)
struct H264Dec_SeqParameterSet
	{
		// for now this contains only the fields we care about
		uint32 pic_width_in_luma_samples{};
		uint32 pic_height_in_map_units_x16{};
		uint8 frame_mbs_only_flag{};
	};

	void H264Dec_parseScalingList(RBSPInputBitstream& stream, sint32 size)
	{
		sint32 lastScale = 8;
		sint32 nextScale = 8;
		for (sint32 i = 0; i < size; i++)
		{
			if (nextScale != 0)
			{
				sint32 deltaScale = stream.readSV_E();
				nextScale = (lastScale + deltaScale + 256) % 256;
			}
			if (nextScale != 0)
				lastScale = nextScale;
		}
	}

	bool H264Dec_parseSequencePS(RBSPInputBitstream& stream, H264Dec_SeqParameterSet& ps)
	{
		ps = {};
		uint32 profileIdc = stream.readBits<8>();
		if (profileIdc != 66 && profileIdc != 77 && profileIdc != 100)
			return false;
		stream.readBits<8>(); // constraint_set flags
		stream.readBits<8>(); // level_idc
		uint32 seqParameterSetId = stream.readUV_E();
		if (seqParameterSetId >= 32)
			return false;
		if (profileIdc == 100)
		{
			uint32 chromaFormatIdc = stream.readUV_E();
			if (chromaFormatIdc > 1)
				return false;
			stream.readUV_E(); // bit_depth_luma_minus8
			stream.readUV_E(); // bit_depth_chroma_minus8
			stream.readBit(); // qpprime_y_zero_transform_bypass_flag
			if (stream.readBit()) // seq_scaling_matrix_present_flag
			{
				for (sint32 i = 0; i < 8; i++)
				{
					if (stream.readBit())
						H264Dec_parseScalingList(stream, i < 6 ? 16 : 64);
				}
			}
		}
		uint32 log2MaxFrameNumMinus4 = stream.readUV_E();
		if (log2MaxFrameNumMinus4 > 12)
			return false;
		uint32 picOrderCntType = stream.readUV_E();
		if (picOrderCntType > 2)
			return false;
		if (picOrderCntType == 0)
		{
			uint32 log2MaxPicOrderCntLsbMinus4 = stream.readUV_E();
			if (log2MaxPicOrderCntLsbMinus4 > 12)
				return false;
		}
		else if (picOrderCntType == 1)
		{
			stream.readBit(); // delta_pic_order_always_zero_flag
			stream.readSV_E(); // offset_for_non_ref_pic
			stream.readSV_E(); // offset_for_top_to_bottom_field
			uint32 numRefFramesInPicOrderCntCycle = stream.readUV_E();
			if (numRefFramesInPicOrderCntCycle > 0xFF)
				return false;
			for (uint32 i = 0; i < numRefFramesInPicOrderCntCycle; i++)
				stream.readSV_E();
		}
		uint32 maxNumRefFrames = stream.readUV_E();
		if (maxNumRefFrames > 16)
			return false;
		stream.readBit(); // gaps_in_frame_num_value_allowed_flag
		uint32 picWidthInMbsMinus1 = stream.readUV_E();
		uint32 width = 16 * (picWidthInMbsMinus1 + 1);
		if ((width & 0xFFF0) < 0x10)
			return false;
		uint32 picHeightInMapUnitsMinus1 = stream.readUV_E();
		uint32 heightInMapUnitsX16 = 16 * (picHeightInMapUnitsMinus1 + 1);
		if ((heightInMapUnitsX16 & 0xFFF0) < 0x10)
			return false;
		ps.pic_width_in_luma_samples = width;
		ps.pic_height_in_map_units_x16 = heightInMapUnitsX16;
		ps.frame_mbs_only_flag = stream.readBit();
		if (!ps.frame_mbs_only_flag)
			stream.readBit(); // mb_adaptive_frame_field_flag
		stream.readBit(); // direct_8x8_inference_flag
		if (stream.readBit()) // frame_cropping_flag
		{
			stream.readUV_E(); // frame_crop_left_offset
			stream.readUV_E(); // frame_crop_right_offset
			stream.readUV_E(); // frame_crop_top_offset
			stream.readUV_E(); // frame_crop_bottom_offset
		}
		stream.readBit(); // vui_parameters_present_flag
		// vui parsing unnecessary as we currently dont need any of the fields
		return true;
	}
	// find the first framedata slice (if there is any) and check if the type is idr
	bool IsIDRSlice(uint8* streamData, sint32 length)
	{
		NALInputBitstream nalStream(streamData, length);
		RBSPInputBitstream rbspStream;
		while (nalStream.getNextRBSP(rbspStream))
		{
			// parse NAL header
			uint8 nalHeaderByte = rbspStream.readU8();
			if ((nalHeaderByte & 0x80) == 0)
			{
				uint8 nal_unit_type = (nalHeaderByte >> 0) & 0x1f;
				if (nal_unit_type == 1) // non-idr
					return false;
				else if (nal_unit_type == 5) // idr
					return true;
			}
			else
			{
				cemu_assert_suspicious();
				return false; // corrupted stream?
			}
		}
		return false;
	}
	H264DEC_STATUS H264DECCheckDecunitLength(void* workMemory, uint8* data, uint32 maxLength, uint32 offset, uint32be* unitLengthOut)
	{
		// todo: our implementation for this currently doesn't parse slice headers and instead assumes that each frame is encoded into a single NAL slice. For all known cases this is sufficient but it doesn't match console behavior for cases where frames are split into multiple NALs
		if (offset >= maxLength || maxLength < 4)
		{
			return H264DEC_STATUS::INVALID_PARAM;
		}

		data += offset;
		maxLength -= offset;

		NALInputBitstream nalStream(data, maxLength);

		if (nalStream.hasError())
		{
			cemu_assert_debug(false);
			return H264DEC_STATUS::BAD_STREAM;
		}

		// search for start code
		sint32 startCodeOffset = 0;
		bool hasStartcode = false;
		while (startCodeOffset < (sint32)(maxLength - 3))
		{
			if (data[startCodeOffset + 0] == 0x00 && data[startCodeOffset + 1] == 0x00 && data[startCodeOffset + 2] == 0x01)
			{
				hasStartcode = true;
				break;
			}
			startCodeOffset++;
		}
		if (hasStartcode == false)
			return H264DEC_STATUS::BAD_STREAM;
		data += startCodeOffset;
		maxLength -= startCodeOffset;

		// parse NAL data
		while (true)
		{
			if (nalStream.isEndOfStream())
				break;
			RBSPInputBitstream rbspStream;
			if (nalStream.getNextRBSP(rbspStream, true) == false)
				break;

			sint32 streamSubOffset = (sint32)(rbspStream.getBasePtr() - data);
			sint32 streamSubLength = rbspStream.getBaseLength();

			// parse NAL header
			uint8 nalHeaderByte = rbspStream.readU8();
			if ((nalHeaderByte & 0x80) != 0)
			{
				// MSB must be zero
				cemu_assert_debug(false);
				continue;
			}
			uint8 nal_ref_idc = (nalHeaderByte >> 5) & 0x3;
			uint8 nal_unit_type = (nalHeaderByte >> 0) & 0x1f;
			if (nal_unit_type == 14 || nal_unit_type == 20 || nal_unit_type == 21)
			{
				cemu_assert_debug(false);
				continue;
			}
			switch (nal_unit_type)
			{
			case 1:
			case 5:
			{
				*unitLengthOut = (sint32)((rbspStream.getBasePtr() + rbspStream.getBaseLength()) - data) + startCodeOffset;
				return H264DEC_STATUS::SUCCESS;
			}
			case 6:
				// SEI
				break;
			case 7:
				// SPS
				break;
			case 8:
				// PPS
				break;
			case 9:
				// access unit delimiter
				break;
			case 10:
				// end of sequence
				break;
			default:
				cemuLog_logDebug(LogType::Force, "Unsupported NAL unit type {}", nal_unit_type);
				cemu_assert_unimplemented();
				// todo
				break;
			}
		}
		return H264DEC_STATUS::BAD_STREAM;
	}
