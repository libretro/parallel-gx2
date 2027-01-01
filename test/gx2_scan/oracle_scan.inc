/* from GX2.cpp */
#define GX2_TV_RENDER_NONE			0
#define GX2_TV_RENDER_480			1
#define GX2_TV_RENDER_480_WIDE		2
#define GX2_TV_RENDER_720			3
#define GX2_TV_RENDER_720I			4
#define GX2_TV_RENDER_1080			5
#define GX2_TV_RENDER_COUNT			6

struct
{
	sint32 width;
	sint32 height;
}tvScanBufferResolutions[GX2_TV_RENDER_COUNT] = {
0,0,
640,480,
854,480,
1280,720,
1280,720,
1920,1080
};


void gx2Export_GX2CopyColorBufferToScanBuffer(PPCInterpreter_t* hCPU)
{
	cemuLog_log(LogType::GX2, "GX2CopyColorBufferToScanBuffer(0x{:08x},{})", hCPU->gpr[3], hCPU->gpr[4]);
	GX2::GX2ReserveCmdSpace(10);

	// todo: proper implementation

	GX2ColorBuffer* colorBuffer = (GX2ColorBuffer*)memory_getPointerFromVirtualOffset(hCPU->gpr[3]);

	gx2WriteGather_submitU32AsBE(pm4HeaderType3(IT_HLE_COPY_COLORBUFFER_TO_SCANBUFFER, 9));
	gx2WriteGather_submitU32AsBE(memory_virtualToPhysical(colorBuffer->surface.imagePtr));
	gx2WriteGather_submitU32AsBE((uint32)colorBuffer->surface.width);
	gx2WriteGather_submitU32AsBE((uint32)colorBuffer->surface.height);
	gx2WriteGather_submitU32AsBE((uint32)colorBuffer->surface.pitch);
	gx2WriteGather_submitU32AsBE((uint32)colorBuffer->surface.tileMode.value());
	gx2WriteGather_submitU32AsBE((uint32)colorBuffer->surface.swizzle);
	gx2WriteGather_submitU32AsBE((uint32)colorBuffer->viewFirstSlice);
	gx2WriteGather_submitU32AsBE((uint32)colorBuffer->surface.format.value());
	gx2WriteGather_submitU32AsBE(hCPU->gpr[4]);

	osLib_returnFromFunction(hCPU, 0);
}


void gx2Export_GX2CalcTVSize(PPCInterpreter_t* hCPU)
{
	uint32 tvRenderMode = hCPU->gpr[3];
	Latte::E_GX2SURFFMT format = (Latte::E_GX2SURFFMT)hCPU->gpr[4];
	uint32 bufferingMode = hCPU->gpr[5];
	uint32 outputSizeMPTR = hCPU->gpr[6];
	uint32 outputScaleNeededMPTR = hCPU->gpr[7];

	cemu_assert(tvRenderMode < GX2_TV_RENDER_COUNT);

	uint32 width = tvScanBufferResolutions[tvRenderMode].width;
	uint32 height = tvScanBufferResolutions[tvRenderMode].height;

	GX2ColorBuffer colorBuffer;
	memset(&colorBuffer, 0, sizeof(GX2ColorBuffer));
	_GX2InitScanBuffer(&colorBuffer, width, height, format);

	uint32 imageSize = colorBuffer.surface.imageSize;
	uint32 alignment = colorBuffer.surface.alignment;

	uint32 alignmentPaddingSize = (alignment - (imageSize%alignment)) % alignment;

	uint32 uknMult = 1; // probably for interlaced?
	if (tvRenderMode == GX2_TV_RENDER_720I)
		uknMult = 2;

	uint32 adjustedBufferingMode = bufferingMode;
	if (tvRenderMode < GX2_TV_RENDER_720)
		adjustedBufferingMode = 4;

	uint32 bufferedImageSize = (imageSize + alignmentPaddingSize) * adjustedBufferingMode;
	bufferedImageSize = bufferedImageSize * uknMult - alignmentPaddingSize;

	memory_writeU32(outputSizeMPTR, bufferedImageSize);
	memory_writeU32(outputScaleNeededMPTR, 0); // todo
	osLib_returnFromFunction(hCPU, 0);
}

void gx2Export_GX2CalcDRCSize(PPCInterpreter_t* hCPU)
{

	ppcDefineParamS32(drcMode, 0);
	ppcDefineParamU32(format, 1);
	ppcDefineParamU32(bufferingMode, 2);
	ppcDefineParamMPTR(sizeMPTR, 3);
	ppcDefineParamMPTR(scaleNeededMPTR, 4);

	uint32 width = 0;
	uint32 height = 0;
	if (drcMode > 0)
	{
		width = 854;
		height = 480;
	}

	GX2ColorBuffer colorBuffer = {};
	memset(&colorBuffer, 0, sizeof(colorBuffer));
	_GX2InitScanBuffer(&colorBuffer, width, height, (Latte::E_GX2SURFFMT)format);

	uint32 imageSize = colorBuffer.surface.imageSize;
	uint32 alignment = colorBuffer.surface.alignment;

	uint32 alignmentPaddingSize = (alignment - (imageSize%alignment)) % alignment;


	uint32 adjustedBufferingMode = bufferingMode;

	uint32 bufferedImageSize = (imageSize + alignmentPaddingSize) * adjustedBufferingMode;
	bufferedImageSize = bufferedImageSize - alignmentPaddingSize;

	memory_writeU32(sizeMPTR, bufferedImageSize);
	memory_writeU32(scaleNeededMPTR, 0);

	osLib_returnFromFunction(hCPU, 0);
}


void gx2Export_GX2SetSemaphore(PPCInterpreter_t* hCPU)
{
	cemuLog_log(LogType::GX2, "GX2SetSemaphore(0x{:08x},{})", hCPU->gpr[3], hCPU->gpr[4]);
	ppcDefineParamMPTR(semaphoreMPTR, 0);
	ppcDefineParamS32(mode, 1);

	uint32 SEM_SEL;

	if (mode == 0)
	{
		// wait
		SEM_SEL = 7;
	}
	else if (mode == 1)
	{
		// signal
		SEM_SEL = 6;
	}
	else
	{
		cemu_assert_debug(false);
		osLib_returnFromFunction(hCPU, 0);
		return;
	}
	uint32 semaphoreControl = (SEM_SEL << 29);
	semaphoreControl |= 0x1000; // WAIT_ON_SIGNAL

	GX2::GX2ReserveCmdSpace(3);
	gx2WriteGather_submitU32AsBE(pm4HeaderType3(IT_MEM_SEMAPHORE, 2));
	gx2WriteGather_submitU32AsBE(memory_virtualToPhysical(semaphoreMPTR)); // semaphore physical address
	gx2WriteGather_submitU32AsBE(semaphoreControl); // control

	osLib_returnFromFunction(hCPU, 0);
}


/* from GX2_Event.cpp */
	void GX2SetGPUFence(uint32be* fencePtr, uint32 mask, uint32 compareOp, uint32 compareValue)
	{
		GX2ReserveCmdSpace(7);
		uint8 compareOpTable[] = { 0x7,0x1,0x3,0x2,0x6,0x4,0x5,0x0 };
		gx2WriteGather_submitU32AsBE(pm4HeaderType3(IT_WAIT_REG_MEM, 6));
		gx2WriteGather_submitU32AsBE((uint32)(compareOpTable[compareOp & 7]) | 0x10); // compare operand + memory select (0x10)
		gx2WriteGather_submitU32AsBE(memory_virtualToPhysical(memory_getVirtualOffsetFromPointer(fencePtr)) | 2); // physical address + type size flag(?)
		gx2WriteGather_submitU32AsBE(0); // ukn, always set to 0
		gx2WriteGather_submitU32AsBE(compareValue); // fence value
		gx2WriteGather_submitU32AsBE(mask); // fence mask
		gx2WriteGather_submitU32AsBE(0xA); // unknown purpose
	}

	enum class GX2PipeEventType : uint32
	{
		TOP = 0,
		BOTTOM = 1,
		BOTTOM_AFTER_FLUSH = 2
	};

	void GX2SubmitUserTimeStamp(uint64* timestampOut, uint64 value, GX2PipeEventType eventType, uint32 triggerInterrupt)
	{
		GX2ReserveCmdSpace(11);

		MPTR physTimestampAddr = memory_virtualToPhysical(memory_getVirtualOffsetFromPointer(timestampOut));
		uint32 valHigh = (uint32)(value >> 32);
		uint32 valLow = (uint32)(value & 0xffffffff);

		if (eventType == GX2PipeEventType::TOP)
		{
			// write when on top of pipe
			gx2WriteGather_submitU32AsBE(pm4HeaderType3(IT_MEM_WRITE, 4));
			gx2WriteGather_submitU32AsBE(physTimestampAddr | 0x2);
			gx2WriteGather_submitU32AsBE(0); // 0x40000 -> 32bit write, 0x0 -> 64bit write?
			gx2WriteGather_submitU32AsBE(valLow); // low
			gx2WriteGather_submitU32AsBE(valHigh); // high
			if (triggerInterrupt != 0)
			{
				// top callback
				gx2WriteGather_submitU32AsBE(0x0000304A);
				gx2WriteGather_submitU32AsBE(0x40000000);
			}
		}
		else if (eventType == GX2PipeEventType::BOTTOM_AFTER_FLUSH)
		{
			// write when on bottom of pipe
			gx2WriteGather_submitU32AsBE(pm4HeaderType3(IT_MEM_WRITE, 4));
			gx2WriteGather_submitU32AsBE(physTimestampAddr | 0x2);
			gx2WriteGather_submitU32AsBE(0); // 0x40000 -> 32bit write, 0x0 -> 64bit write?
			gx2WriteGather_submitU32AsBE(valLow); // low
			gx2WriteGather_submitU32AsBE(valHigh); // high
			// trigger CB
			if (triggerInterrupt != 0)
			{
				// bottom callback
				// todo -> Fix this
				gx2WriteGather_submitU32AsBE(0x0000304B); // hax -> This event is handled differently and uses a different packet?
				gx2WriteGather_submitU32AsBE(0x40000000);
				// trigger bottom of pipe callback
				// used by Mario & Sonic Rio
				gx2WriteGather_submitU32AsBE(pm4HeaderType3(IT_HLE_BOTTOM_OF_PIPE_CB, 3));
				gx2WriteGather_submitU32AsBE(physTimestampAddr);
				gx2WriteGather_submitU32AsBE(valLow); // low
				gx2WriteGather_submitU32AsBE(valHigh); // high
			}
		}
		else if (eventType == GX2PipeEventType::BOTTOM)
		{
			// fix this
			// write timestamp when on bottom of pipe
			if (triggerInterrupt != 0)
			{
				// write value and trigger CB
				// todo: Use correct packet
				gx2WriteGather_submitU32AsBE(pm4HeaderType3(IT_HLE_BOTTOM_OF_PIPE_CB, 3));
				gx2WriteGather_submitU32AsBE(physTimestampAddr);
				gx2WriteGather_submitU32AsBE(valLow); // low
				gx2WriteGather_submitU32AsBE(valHigh); // high
			}
			else
			{
				// write value but don't trigger CB
				gx2WriteGather_submitU32AsBE(pm4HeaderType3(IT_MEM_WRITE, 4));
				gx2WriteGather_submitU32AsBE(physTimestampAddr | 0x2);
				gx2WriteGather_submitU32AsBE(0); // 0x40000 -> 32bit write, 0x0 -> 64bit write?
				gx2WriteGather_submitU32AsBE(valLow); // low
				gx2WriteGather_submitU32AsBE(valHigh); // high
			}
		}
		else
		{
			cemu_assert_debug(false);
		}
	}
