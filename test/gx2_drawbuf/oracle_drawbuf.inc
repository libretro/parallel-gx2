// from GX2_Draw.cpp and GX2_Resource.cpp: the attribute buffer set, the
// immediate draw, a GX2R buffer's size allocated and alignment
namespace GX2
{
	void GX2SetAttribBuffer(uint32 bufferIndex, uint32 sizeInBytes, uint32 stride, void* data)
	{
		GX2ReserveCmdSpace(9);
		MPTR physicalAddress = memory_virtualToPhysical(memory_getVirtualOffsetFromPointer(data));
		// write PM4 command
		gx2WriteGather_submit(
			pm4HeaderType3(IT_SET_RESOURCE, 8),
			0x8C0 + bufferIndex * 7,
			physicalAddress,
			sizeInBytes - 1, // size
			(stride & 0xFFFF) << 11, // stride
			0, // ukn
			0, // ukn
			0, // ukn
			0xC0000000); // ukn
	}

	void GX2DrawIndexedImmediateEx(GX2PrimitiveMode2 primitiveMode, uint32 count, GX2IndexType indexType, void* indexData, uint32 baseVertex, uint32 numInstances)
	{
		uint32* indexDataU32 = (uint32*)indexData;
		uint32 numIndexU32s;
		bool use32BitIndices = false;
		if (indexType == GX2IndexType::U16_BE || indexType == GX2IndexType::U16_LE)
		{
			// 16bit indices
			numIndexU32s = (count + 1) / 2;
		}
		else if (indexType == GX2IndexType::U32_BE || indexType == GX2IndexType::U32_LE)
		{
			// 32bit indices
			numIndexU32s = count;
			use32BitIndices = true;
		}
		else
		{
			cemu_assert_unimplemented();
		}

		GX2ReserveCmdSpace(3 + 3 + 3 + 2 + 2 + 6 + 3 + numIndexU32s);

		if (numIndexU32s > 0x4000 - 2)
		{
			cemuLog_log(LogType::Force, "GX2DrawIndexedImmediateEx(): Draw exceeds maximum PM4 command size. Keep index size below 16KiB minus 8 byte");
			return;
		}

		// set base vertex
		gx2WriteGather_submitU32AsBE(pm4HeaderType3(IT_SET_CTL_CONST, 2));
		gx2WriteGather_submitU32AsBE(0);
		gx2WriteGather_submitU32AsBE(baseVertex);
		// set primitive mode
		gx2WriteGather_submitU32AsBE(pm4HeaderType3(IT_SET_CONFIG_REG, 2));
		gx2WriteGather_submitU32AsBE(Latte::REGADDR::VGT_PRIMITIVE_TYPE - 0x2000);
		gx2WriteGather_submitU32AsBE((uint32)primitiveMode);
		// set index type
		gx2WriteGather_submitU32AsBE(pm4HeaderType3(IT_INDEX_TYPE, 1));
		gx2WriteGather_submitU32AsBE((uint32)indexType);
		// set number of instances
		gx2WriteGather_submitU32AsBE(pm4HeaderType3(IT_NUM_INSTANCES, 1));
		gx2WriteGather_submitU32AsBE((uint32)numInstances);
		// request indexed draw with indices embedded into command buffer
		gx2WriteGather_submitU32AsBE(pm4HeaderType3(IT_DRAW_INDEX_IMMD, 2 + numIndexU32s) | 0x00000001);
		gx2WriteGather_submitU32AsBE(count);
		gx2WriteGather_submitU32AsBE(0); // ukn
		if (use32BitIndices)
		{
			for (uint32 i = 0; i < numIndexU32s; i++)
			{
				gx2WriteGather_submitU32AsLE(indexDataU32[i]);
			}
		}
		else
		{
			for (uint32 i = 0; i < numIndexU32s; i++)
			{
				uint32 indexPair = indexDataU32[i];
				// swap index pair
				indexPair = (indexPair >> 16) | (indexPair << 16);
				gx2WriteGather_submitU32AsLE(indexPair);
			}
		}

	}

	uint32 GX2RGetBufferAllocationSize(GX2RBuffer* buffer)
	{
		return (buffer->GetSize() + 0x3F) & ~0x3F; // pad to 64 byte alignment
	}

	uint32 GX2RGetBufferAlignment(uint32 resFlags)
	{
		if ((resFlags & GX2R_RESFLAG_USAGE_STREAM_OUTPUT) != 0)
			return 0x100;
		if ((resFlags & GX2R_RESFLAG_USAGE_UNIFORM_BLOCK) != 0)
			return 0x100;
		if ((resFlags & GX2R_RESFLAG_USAGE_SHADER_PROGRAM) != 0)
			return 0x100;
		if ((resFlags & GX2R_RESFLAG_USAGE_GS_RINGBUFFER) != 0)
			return 0x100;

		if ((resFlags & GX2R_RESFLAG_USAGE_VERTEX_BUFFER) != 0)
			return 0x40;
		if ((resFlags & GX2R_RESFLAG_USAGE_INDEX_BUFFER) != 0)
			return 0x40;
		if ((resFlags & GX2R_RESFLAG_USAGE_DISPLAY_LIST) != 0)
			return 0x40;

		return 0x100;
	}
}
