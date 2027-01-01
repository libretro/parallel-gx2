/* from GX2_ContextState.cpp */
#define GPU7_REG_AREA_SIZE_CONFIG_REG	0xB00
#define GPU7_REG_AREA_SIZE_CONTEXT_REG	0x400
#define GPU7_REG_AREA_SIZE_ALU_CONST	0x800
#define GPU7_REG_AREA_SIZE_LOOP_CONST	0x60
#define GPU7_REG_AREA_SIZE_RESOURCE		0xD9E
#define GPU7_REG_AREA_SIZE_SAMPLER		0xA2 // (guessed)

#define _GX2_CALC_SHADOWMEM_NUM_U32(__v) (((((__v)*4)+0xFF)&~0xFF)/4)

MPTR gx2CurrentContextStateMPTR = MPTR_NULL;

typedef struct
{
	uint32 regOffset;
	uint32 regCount;
}GX2RegLoadPktEntry_t;

GX2RegLoadPktEntry_t aluConst_loadPktEntries[1] = // base: 0xC000
{
	{0, 0x800},
};

GX2RegLoadPktEntry_t loopConst_loadPktEntries[1] = // base: 0xF880
{
	{0, 0x60},
};

GX2RegLoadPktEntry_t samplerReg_loadPktEntries[3] = // base: 0xF000
{
	{0, 0x36},
	{0x36, 0x36},
	{0x6C, 0x36},
};

GX2RegLoadPktEntry_t configReg_loadPktEntries[0xF] = // base: 0x2000
{
	{0x300, 0x6},
	{0x900, 0x48},
	{0x980, 0x48},
	{0xA00, 0x48},
	{0x310, 0xC},
	{0x542, 0x1},
	{0x235, 0x1},
	{0x232, 0x2},
	{0x23A, 0x1},
	{0x256, 0x1},
	{0x60C, 0x1},
	{0x5C5, 0x1},
	{0x2C8, 0x1},
	{0x363, 0x1},
	{0x404, 0x2}
};

GX2RegLoadPktEntry_t contextReg_loadPktEntries[0x2D] = // base: 0xA000
{
	{0x0, 0x2},
	{0x3, 0x3},
	{0xA, 0x4},
	{0x10, 0x38},
	{0x50, 0x34},
	{0x8E, 0x4},
	{0x94, 0x40},
	{0x100, 0x9},
	{0x10C, 0x3},
	{0x10F, 0x60},
	{0x185, 0xA},
	{0x191, 0x27},
	{0x1E0, 0x9},
	{0x200, 0x1},
	{0x202, 0x7},
	{0xE0, 0x20},
	{0x210, 0x29},
	{0x250, 0x34},
	{0x290, 0x1},
	{0x292, 0x2},
	{0x2A1, 0x1},
	{0x2A5, 0x1},
	{0x2A8, 0x2},
	{0x2AC, 0x3},
	{0x2CA, 0x1},
	{0x2CC, 0x1},
	{0x2CE, 0x1},
	{0x300, 0x9},
	{0x30C, 0x1},
	{0x312, 0x1},
	{0x316, 0x2},
	{0x343, 0x2},
	{0x349, 0x3},
	{0x34C, 0x2},
	{0x351, 0x1},
	{0x37E, 0x6},
	{0x2B4, 0x3},
	{0x2B8, 0x3},
	{0x2BC, 0x3},
	{0x2C0, 0x3},
	{0x2C8, 0x1},
	{0x29B, 0x1},
	{0x8C, 0x1},
	{0xD5, 0x1},
	{0x284, 0xC}
};

GX2RegLoadPktEntry_t resourceReg_loadPktEntries[9] = // base: 0xE000
{
	{0, 0x70},	// ps tex
	{0x380, 0x70},
	{0x460, 0x70}, // vs tex
	{0x7E0, 0x70},
	{0x8B9, 0x7},
	{0x8C0, 0x70},
	{0x930, 0x70}, // gs tex
	{0xCB0, 0x70},
	{0xD89, 0x7}
};

typedef struct
{
	// Hardware view of context state (register areas)
	uint32 areaConfigReg[_GX2_CALC_SHADOWMEM_NUM_U32(GPU7_REG_AREA_SIZE_CONFIG_REG)];
	uint32 areaContextReg[_GX2_CALC_SHADOWMEM_NUM_U32(GPU7_REG_AREA_SIZE_CONTEXT_REG)];
	uint32 areaALUConst[_GX2_CALC_SHADOWMEM_NUM_U32(GPU7_REG_AREA_SIZE_ALU_CONST)];
	uint32 areaLoopConst[_GX2_CALC_SHADOWMEM_NUM_U32(GPU7_REG_AREA_SIZE_LOOP_CONST)];
	uint32 areaResource[_GX2_CALC_SHADOWMEM_NUM_U32(GPU7_REG_AREA_SIZE_RESOURCE)];
	uint32 areaSampler[_GX2_CALC_SHADOWMEM_NUM_U32(GPU7_REG_AREA_SIZE_SAMPLER)];
}GX2HwContextState_t;

typedef struct
{
	GX2HwContextState_t hwContext;
	uint32 enableProfling;
	/* + 0x9804 */ uint32be loadDL_size;
	uint8 ukn9808[0x3FC-4];
	uint8 ukn9C00[0x200];
	/* +0x9E00 */ uint8 loadDL_buffer[0x300]; // this displaylist caches the IT_LOAD_* commands for swapping out context
}GX2ContextState_t;

static_assert(offsetof(GX2ContextState_t, loadDL_size) == 0x9804);
static_assert(sizeof(GX2ContextState_t) == 0xA100);

uint32 _GX2Context_CalcShadowMemSize(uint32 regCount)
{
	return (regCount*4+0xFF)&~0xFF;
}

uint32 _GX2Context_CalcStateSize()
{
	uint32 contextStateSize = 0;
	contextStateSize += _GX2Context_CalcShadowMemSize(GPU7_REG_AREA_SIZE_CONFIG_REG);
	contextStateSize += _GX2Context_CalcShadowMemSize(GPU7_REG_AREA_SIZE_CONTEXT_REG);
	contextStateSize += _GX2Context_CalcShadowMemSize(GPU7_REG_AREA_SIZE_ALU_CONST);
	contextStateSize += _GX2Context_CalcShadowMemSize(GPU7_REG_AREA_SIZE_LOOP_CONST);
	contextStateSize += _GX2Context_CalcShadowMemSize(GPU7_REG_AREA_SIZE_RESOURCE);
	contextStateSize += _GX2Context_CalcShadowMemSize(GPU7_REG_AREA_SIZE_SAMPLER);
	return contextStateSize;
}

void _GX2Context_CreateLoadDL()
{
	GX2::GX2ReserveCmdSpace(3);
	gx2WriteGather_submitU32AsBE(pm4HeaderType3(IT_CONTEXT_CONTROL, 2));
	gx2WriteGather_submitU32AsBE(0x80000077);
	gx2WriteGather_submitU32AsBE(0x80000077);
}

void _GX2Context_WriteCmdDisableStateShadowing()
{
	GX2::GX2ReserveCmdSpace(3);
	gx2WriteGather_submitU32AsBE(pm4HeaderType3(IT_CONTEXT_CONTROL, 2));
	gx2WriteGather_submitU32AsBE(0x80000000);
	gx2WriteGather_submitU32AsBE(0x80000000);
}

void _GX2Context_cmdLoad(void* gx2ukn, uint32 pm4Header, MPTR physAddrRegArea, uint32 waitForIdle, uint32 numRegOffsetEntries, GX2RegLoadPktEntry_t* regOffsetEntries)
{
	GX2::GX2ReserveCmdSpace(3 + numRegOffsetEntries*2);
	gx2WriteGather_submitU32AsBE(pm4Header);
	gx2WriteGather_submitU32AsBE(physAddrRegArea);
	gx2WriteGather_submitU32AsBE(waitForIdle);
	for(uint32 i=0; i<numRegOffsetEntries; i++)
	{
		gx2WriteGather_submitU32AsBE(regOffsetEntries[i].regOffset); // regOffset
		gx2WriteGather_submitU32AsBE(regOffsetEntries[i].regCount); // regCount
	}
}

#define __cmdStateLoad(__gx2State, __pm4Command, __regArea, __waitForIdle, __regLoadPktEntries) _GX2Context_cmdLoad(NULL, pm4HeaderType3(__pm4Command, 2+sizeof(__regLoadPktEntries)/sizeof(__regLoadPktEntries[0])*2), memory_virtualToPhysical(memory_getVirtualOffsetFromPointer(__regArea)), __waitForIdle, sizeof(__regLoadPktEntries)/sizeof(__regLoadPktEntries[0]), __regLoadPktEntries)

void _GX2Context_WriteCmdRestoreState(GX2ContextState_t* gx2ContextState, uint32 ukn)
{
	MPTR physAddrContextState = memory_virtualToPhysical(memory_getVirtualOffsetFromPointer(gx2ContextState));
	_GX2Context_CreateLoadDL();
	__cmdStateLoad(NULL, IT_LOAD_CONFIG_REG, gx2ContextState->hwContext.areaConfigReg, 0x80000000, configReg_loadPktEntries);
	__cmdStateLoad(NULL, IT_LOAD_CONTEXT_REG, gx2ContextState->hwContext.areaContextReg, 0, contextReg_loadPktEntries);
	__cmdStateLoad(NULL, IT_LOAD_ALU_CONST, gx2ContextState->hwContext.areaALUConst, 0, aluConst_loadPktEntries);
	__cmdStateLoad(NULL, IT_LOAD_LOOP_CONST, gx2ContextState->hwContext.areaLoopConst, 0, loopConst_loadPktEntries);
	__cmdStateLoad(NULL, IT_LOAD_RESOURCE, gx2ContextState->hwContext.areaResource, 0, resourceReg_loadPktEntries);
	__cmdStateLoad(NULL, IT_LOAD_SAMPLER, gx2ContextState->hwContext.areaSampler, 0, samplerReg_loadPktEntries);
}


/* from GX2_Misc.cpp */
	using GX2InitArg = uint32;
	enum class GX2InitArgId : GX2InitArg
	{
		EndOfArgs = 0,
		CommandPoolBase = 1,
		CommandPoolSize = 2,
		UknArg7 = 7,
		UknArg8 = 8,
		UknArg9 = 9,
		UknArg11 = 11,
	};


void InitArgs(betype<GX2InitArg>* initArgStream, MEMPTR<void>& commandPoolBaseOut, uint32& commandPoolSizeOut)
{

		// parse init params from the stream
		MEMPTR<void> commandPoolBase = nullptr;
		uint32 commandPoolSize = 0;
		if (initArgStream)
		{
			while (true)
			{
				GX2InitArgId paramId = static_cast<GX2InitArgId>((GX2InitArg)*initArgStream);
				initArgStream++;
				if (paramId == GX2InitArgId::EndOfArgs)
				{
					break;
				}
				else if (paramId == GX2InitArgId::CommandPoolBase)
				{
					commandPoolBase = MEMPTR<void>(*initArgStream);
					initArgStream++;
				}
				else if (paramId == GX2InitArgId::CommandPoolSize)
				{
					commandPoolSize = *initArgStream;
					initArgStream++;
				}
				else if (paramId == GX2InitArgId::UknArg7 ||
					paramId == GX2InitArgId::UknArg8 ||
					paramId == GX2InitArgId::UknArg9 ||
					paramId == GX2InitArgId::UknArg11)
				{
					initArgStream++;
				}
				else
				{
					cemuLog_log(LogType::Force, "GX2Init: Unsupported init arg {}", (uint32)paramId);
				}
			}
		}

	commandPoolBaseOut = commandPoolBase;
	commandPoolSizeOut = commandPoolSize;
}


	void GX2Invalidate(GX2InvalidationFlag invalidationFlags, MPTR invalidationAddr, uint32 invalidationSize)
	{
		Latte::E_COHER_CNTL coherCntl{};

	    if (HAS_FLAG(invalidationFlags, GX2InvalidationFlag::GPU_ATTRIB) || HAS_FLAG(invalidationFlags, GX2InvalidationFlag::GPU_TEXTURE))
	        coherCntl |= Latte::E_COHER_CNTL::TC_ACTION_ENA;

	    if (HAS_FLAG(invalidationFlags, GX2InvalidationFlag::GPU_UNIFORM_BLOCK))
	        coherCntl |= Latte::E_COHER_CNTL::TC_ACTION_ENA | Latte::E_COHER_CNTL::SH_ACTION_ENA;

	    if (HAS_FLAG(invalidationFlags, GX2InvalidationFlag::GPU_SHADER))
	        coherCntl |= Latte::E_COHER_CNTL::SH_ACTION_ENA;

	    if (HAS_FLAG(invalidationFlags, GX2InvalidationFlag::GPU_COLOR_BUFFER))
	    {
	        coherCntl |= Latte::E_COHER_CNTL::CB_ACTION_ENA | Latte::E_COHER_CNTL::CB_ALL_DEST_BASE_ENA;
	    }

	    if (HAS_FLAG(invalidationFlags, GX2InvalidationFlag::GPU_DEPTH_BUFFER))
	        coherCntl |= Latte::E_COHER_CNTL::DB_ACTION_ENA | Latte::E_COHER_CNTL::DB_DEST_BASE_ENA;

	    if (HAS_FLAG(invalidationFlags, GX2InvalidationFlag::GPU_STREAM_OUT))
	    {
	        coherCntl |= Latte::E_COHER_CNTL::SX_ACTION_ENA
	                   | Latte::E_COHER_CNTL::SO0_DEST_BASE_ENA | Latte::E_COHER_CNTL::SO1_DEST_BASE_ENA
	                   | Latte::E_COHER_CNTL::SO2_DEST_BASE_ENA | Latte::E_COHER_CNTL::SO3_DEST_BASE_ENA;
	    }

	    if (HAS_FLAG(invalidationFlags, GX2InvalidationFlag::GPU_EXPORT_BUFFER))
	    {
	        coherCntl |= Latte::E_COHER_CNTL::SX_ACTION_ENA
	                   | Latte::E_COHER_CNTL::DB_ACTION_ENA
	                   | Latte::E_COHER_CNTL::CB_ACTION_ENA
	                   | Latte::E_COHER_CNTL::TC_ACTION_ENA
	                   | Latte::E_COHER_CNTL::DEST_BASE_0_ENA;
	    }

	    if (HAS_FLAG(invalidationFlags, GX2InvalidationFlag::CPU))
	        LatteBufferCache_notifyDCFlush(invalidationAddr, invalidationSize);

	    if (coherCntl == static_cast<Latte::E_COHER_CNTL>(0))
	        return; // no GPU-side invalidation

	    coherCntl |= Latte::E_COHER_CNTL::ENGINE_ME;

	    uint32 physicalAddr = memory_virtualToPhysical(invalidationAddr);
	    uint32 sizeUnits = (invalidationSize == 0xFFFFFFFFu) ? 0x00FFFFFFu : ((invalidationSize + 0xFF) >> 8);

	    GX2ReserveCmdSpace(5);
	    gx2WriteGather_submitU32AsBE(pm4HeaderType3(IT_SURFACE_SYNC, 4));
	    gx2WriteGather_submitU32AsBE(static_cast<uint32>(coherCntl));
	    gx2WriteGather_submitU32AsBE(sizeUnits);
	    gx2WriteGather_submitU32AsBE(physicalAddr >> 8);
	    gx2WriteGather_submitU32AsBE(4u);
	}
