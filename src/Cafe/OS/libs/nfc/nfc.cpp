#include "Cafe/OS/common/OSCommon.h"
#include "util/helpers/MappedFile.h"
#include "Cafe/OS/RPL/rpl.h"
#include "Cafe/OS/libs/nfc/nfc.h"
#include "Cafe/OS/libs/nn_nfp/nn_nfp.h"
#include "Common/FileStream.h"
#include "util/helpers/mailbox.h"

#include "nfc_tag_v0.h"

#define NFC_MODE_INVALID	-1
#define NFC_MODE_IDLE		0
#define NFC_MODE_ACTIVE		1

#define NFC_STATE_UNINITIALIZED		0x0
#define NFC_STATE_INITIALIZED		0x1
#define NFC_STATE_IDLE			0x2
#define NFC_STATE_READ			0x3
#define NFC_STATE_WRITE			0x4
#define NFC_STATE_ABORT			0x5
#define NFC_STATE_FORMAT		0x6
#define NFC_STATE_SET_READ_ONLY		0x7
#define NFC_STATE_TAG_PRESENT		0x8
#define NFC_STATE_DETECT		0x9
#define NFC_STATE_SEND_RAW_DATA		0xA

#define NFC_STATUS_COMMAND_COMPLETE	0x1
#define NFC_STATUS_READY		0x2
#define NFC_STATUS_HAS_TAG		0x4

namespace nfc
{
	struct NFCContext
	{
		bool isInitialized;
		uint32 state;
		sint32 mode;
		bool hasTag;

		uint32 nfcStatus;
		// on g_frameTimeMs: when the tag was touched, and when the discovery
		// began and how long it lasts, where it ends at all
		uint32 touchTime;
		uint32 discoveryStart;
		uint32 discoveryTimeout;
		bool discoveryEnds;
		struct {
			NFCUid uid;
			NFCUid mask;
		} filter;

		MPTR tagDetectCallback;
		void* tagDetectContext;
		MPTR abortCallback;
		void* abortContext;
		MPTR rawCallback;
		void* rawContext;
		MPTR readCallback;
		void* readContext;
		MPTR writeCallback;
		void* writeContext;
		MPTR getTagInfoCallback;

		SysAllocator<NFCTagInfo> tagInfo;

		fs::path tagPath;
		// the tag the title has, while hasTagData
		nfc_tag_v0_t tag;
		bool hasTagData;

		// what NFCWrite was given, to the most a tag holds
		uint32 writeSize;
		uint8 writeData[NFC_TAG_V0_AREA_MAX];
	};
	NFCContext gNFCContexts[2];

	retro_atomic_int_t g_frameTimeMs;

	#define NFC_FRAME_TIME() ((uint32)retro_atomic_load_acquire_int(&g_frameTimeMs))

	// A discovery of timeoutMs from now, none for 0
	#define NFC_SET_DISCOVERY(ctx, timeoutMs) do { \
		(ctx)->discoveryEnds = (timeoutMs) != 0; \
		(ctx)->discoveryStart = NFC_FRAME_TIME(); \
		(ctx)->discoveryTimeout = (timeoutMs); \
	} while (0)

	// A tag touched on the host's side, waiting for the title's, which takes
	// it in NFCProc: the context is the title's threads' alone
	static mailbox_t s_touchMailbox;
	static_assert(NFC_V0_TAG_SIZE == NFC_TAG_V0_SIZE);
	static uint8 s_touchedTag[NFC_V0_TAG_SIZE];
	static fs::path s_touchedPath;
	// the frontend's serial of that tag, 0 for one touched from a file
	static uint32 s_touchedSerial;
	// the same of the tag the title has
	static uint32 s_activeSerial;

	// A tag of the frontend's the title wrote, waiting for the host's side:
	// only retro_run can reach the frontend's reader
	static mailbox_t s_writeMailbox;
	static uint8 s_writtenTag[NFC_V0_TAG_SIZE];
	static uint32 s_writtenSerial;

	// Whether the title looks for a tag and has none, as the host's side
	// reads it
	static retro_atomic_int_t s_wantsTag;

	static void __NFCTakeTouchedTag(NFCContext* ctx)
	{
		if (!mailbox_begin_take(&s_touchMailbox))
			return;
		// checked where it was put: it parses
		if (nfc_tag_v0_parse(&ctx->tag, s_touchedTag))
		{
			ctx->hasTagData = true;
			ctx->tagPath = s_touchedPath;
			s_activeSerial = s_touchedSerial;
			ctx->nfcStatus |= NFC_STATUS_HAS_TAG;
			ctx->touchTime = NFC_FRAME_TIME();
		}
		mailbox_end_take(&s_touchMailbox);
	}

	static bool __NFCPutTouchedTag(const void* data, const fs::path* filePath, uint32 serial)
	{
		if (!mailbox_begin_put(&s_touchMailbox))
			return false;
		memcpy(s_touchedTag, data, NFC_V0_TAG_SIZE);
		if (filePath)
			s_touchedPath = *filePath;
		else
			s_touchedPath.clear();
		s_touchedSerial = serial;
		mailbox_end_put(&s_touchMailbox);
		return true;
	}

	sint32 NFCInit(uint32 chan)
	{
		return NFCInitEx(chan, 0);
	}

	void __NFCClearContext(NFCContext* context)
	{
		context->isInitialized = false;
		context->state = NFC_STATE_UNINITIALIZED;
		context->mode = NFC_MODE_IDLE;
		context->hasTag = false;

		context->nfcStatus = NFC_STATUS_READY;
		// one that has ended
		context->discoveryEnds = true;
		context->discoveryStart = 0;
		context->discoveryTimeout = 0;

		context->tagDetectCallback = MPTR_NULL;
		context->tagDetectContext = nullptr;
		context->abortCallback = MPTR_NULL;
		context->abortContext = nullptr;
		context->rawCallback = MPTR_NULL;
		context->rawContext = nullptr;
		context->readCallback = MPTR_NULL;
		context->readContext = nullptr;
		context->writeCallback = MPTR_NULL;
		context->writeContext = nullptr;

		context->tagPath = "";
		context->hasTagData = false;
		context->writeSize = 0;

		if (context == &gNFCContexts[0])
			retro_atomic_store_release_int(&s_wantsTag, 0);
	}

	sint32 NFCInitEx(uint32 chan, uint32 powerMode)
	{
		cemu_assert(chan < 2);

		NFCContext* ctx = &gNFCContexts[chan];

		__NFCClearContext(ctx);
		ctx->isInitialized = true;
		ctx->state = NFC_STATE_INITIALIZED;

		return NFC_RESULT_SUCCESS;
	}

	sint32 NFCShutdown(uint32 chan)
	{
		cemu_assert(chan < 2);

		NFCContext* ctx = &gNFCContexts[chan];

		__NFCClearContext(ctx);

		return NFC_RESULT_SUCCESS;
	}

	bool NFCIsInit(uint32 chan)
	{
		cemu_assert(chan < 2);

		return gNFCContexts[chan].isInitialized;
	}

	bool __NFCCompareUid(NFCUid* uid, NFCUid* filterUid, NFCUid* filterMask)
	{
		for (int i = 0; i < sizeof(uid->uid); i++)
		{
			if ((uid->uid[i] & filterMask->uid[i]) != filterUid->uid[i])
			{
				return false;
			}
		}

		return true;
	}

	void __NFCHandleRead(uint32 chan)
	{
		NFCContext* ctx = &gNFCContexts[chan];

		ctx->state = NFC_STATE_IDLE;

		sint32 result;
		StackAllocator<NFCUid> uid;
		bool readOnly = false;
		uint32 dataSize = 0;
		StackAllocator<uint8, 0x200> data;
		uint32 lockedDataSize = 0;
		StackAllocator<uint8, 0x200> lockedData;

		if (ctx->hasTagData)
		{
			// Compare UID: block 0
			memcpy(uid.GetPointer(), ctx->tag.image, sizeof(NFCUid));
			if (__NFCCompareUid(uid.GetPointer(), &ctx->filter.uid, &ctx->filter.mask))
			{
				// The NDEF message's record of unknown type holds the data we
				// care about, read straight into the title's buffers
				static_assert(NFC_TAG_V0_AREA_MAX <= 0x200);
				dataSize = nfc_tag_v0_payload(&ctx->tag, data.GetPointer());
				if (dataSize)
				{
					lockedDataSize = nfc_tag_v0_locked_area(&ctx->tag, lockedData.GetPointer());
					result = NFC_RESULT_SUCCESS;
				}
				else
				{
					result = NFC_MAKE_RESULT(NFC_RESULT_BASE_TAG_PARSE, NFC_RESULT_INVALID_TAG);
				}
			}
			else
			{
				result = NFC_MAKE_RESULT(NFC_RESULT_BASE_READ, NFC_RESULT_UID_MISMATCH);
			}
		}
		else
		{
			result = NFC_MAKE_RESULT(NFC_RESULT_BASE_READ, NFC_RESULT_NO_TAG);
		}

		PPCCoreCallback(ctx->readCallback, chan, result, uid.GetPointer(), readOnly, dataSize, data.GetPointer(), lockedDataSize, lockedData.GetPointer(), ctx->readContext);
	}

	void __NFCHandleWrite(uint32 chan)
	{
		NFCContext* ctx = &gNFCContexts[chan];

		ctx->state = NFC_STATE_IDLE;

		sint32 result;

		if (ctx->hasTagData)
		{
			NFCUid uid;
			memcpy(&uid, ctx->tag.image, sizeof(NFCUid));
			if (__NFCCompareUid(&uid, &ctx->filter.uid, &ctx->filter.mask))
			{
				// Update tag NDEF data, in the tag's bytes: more than the tag
				// holds leaves it as it was
				if (ctx->writeSize > NFC_TAG_V0_AREA_MAX || !nfc_tag_v0_set_payload(&ctx->tag, ctx->writeData, ctx->writeSize))
				{
					result = NFC_MAKE_RESULT(NFC_RESULT_BASE_WRITE, 0x22);
				}
				else if (ctx->tagPath.empty())
				{
					// a tag of the frontend's: where the host's side takes it
					// from, in the next retro_run. One not taken yet is replaced.
					if (mailbox_begin_put(&s_writeMailbox))
					{
						memcpy(s_writtenTag, ctx->tag.image, NFC_V0_TAG_SIZE);
						s_writtenSerial = s_activeSerial;
						mailbox_end_put(&s_writeMailbox);
						result = NFC_RESULT_SUCCESS;
					}
					else
					{
						result = NFC_MAKE_RESULT(NFC_RESULT_BASE_WRITE, 0x22);
					}
				}
				// open file for writing
				else if (FileStream* fs = FileStream::openFile2(ctx->tagPath, true); !fs)
				{
					result = NFC_MAKE_RESULT(NFC_RESULT_BASE_WRITE, 0x22);
				}
				else
				{
					fs->writeData(ctx->tag.image, NFC_V0_TAG_SIZE);
					delete fs;

					result = NFC_RESULT_SUCCESS;
				}
			}
			else
			{
				result = NFC_MAKE_RESULT(NFC_RESULT_BASE_WRITE, NFC_RESULT_UID_MISMATCH);
			}
		}
		else
		{
			result = NFC_MAKE_RESULT(NFC_RESULT_BASE_WRITE, NFC_RESULT_NO_TAG);
		}

		PPCCoreCallback(ctx->writeCallback, chan, result, ctx->writeContext);
	}

	void __NFCHandleAbort(uint32 chan)
	{
		NFCContext* ctx = &gNFCContexts[chan];

		ctx->state = NFC_STATE_IDLE;

		PPCCoreCallback(ctx->abortCallback, chan, 0, ctx->abortContext);
	}

	void __NFCHandleRaw(uint32 chan)
	{
		NFCContext* ctx = &gNFCContexts[chan];

		ctx->state = NFC_STATE_IDLE;

		sint32 result;
		if (ctx->nfcStatus & NFC_STATUS_HAS_TAG)
		{
			result = NFC_RESULT_SUCCESS;
		}
		else
		{
			result = NFC_MAKE_RESULT(NFC_RESULT_BASE_SEND_RAW_DATA, NFC_RESULT_NO_TAG);
		}

		// We don't actually send any commands/responses
		uint32 responseSize = 0;
		void* responseData = nullptr;

		PPCCoreCallback(ctx->rawCallback, chan, result, responseSize, responseData, ctx->rawContext);
	}

	bool __NFCShouldHandleState(NFCContext* ctx)
	{
		// Always handle abort
		if (ctx->state == NFC_STATE_ABORT)
		{
			return true;
		}

		// Do we have a tag?
		if (ctx->nfcStatus & NFC_STATUS_HAS_TAG)
		{
			return true;
		}

		// Did the timeout expire?
		if (ctx->discoveryEnds && NFC_FRAME_TIME() - ctx->discoveryStart >= ctx->discoveryTimeout)
		{
			return true;
		}

		return false;
	}

	void NFCProc(uint32 chan)
	{
		cemu_assert(chan < 2);

		NFCContext* ctx = &gNFCContexts[chan];

		if (!ctx->isInitialized)
		{
			return;
		}

		if (chan == 0)
		{
			__NFCTakeTouchedTag(ctx);
			retro_atomic_store_release_int(&s_wantsTag,
				!(ctx->nfcStatus & NFC_STATUS_HAS_TAG) && (ctx->tagDetectCallback || ctx->state > NFC_STATE_IDLE));
		}

		if (ctx->state == NFC_STATE_INITIALIZED)
		{
			ctx->state = NFC_STATE_IDLE;
		}

		// Check if the detect callback should be called
		if (ctx->nfcStatus & NFC_STATUS_HAS_TAG)
		{
			if (!ctx->hasTag && ctx->state > NFC_STATE_IDLE && ctx->state != NFC_STATE_ABORT)
			{
				if (ctx->tagDetectCallback)
				{
					PPCCoreCallback(ctx->tagDetectCallback, chan, true, ctx->tagDetectContext);
				}

				ctx->hasTag = true;
			}

			// Check if the tag should be removed again
			if (NFC_FRAME_TIME() - ctx->touchTime > 2000)
			{
				ctx->nfcStatus &= ~NFC_STATUS_HAS_TAG;
				ctx->hasTagData = false;
				ctx->tagPath = "";
			}
		}
		else
		{
			if (ctx->hasTag && ctx->state == NFC_STATE_IDLE)
			{
				if (ctx->tagDetectCallback)
				{
					PPCCoreCallback(ctx->tagDetectCallback, chan, false, ctx->tagDetectContext);
				}

				ctx->hasTag = false;
			}
		}

		if (__NFCShouldHandleState(ctx))
		{
			switch (ctx->state)
			{
			case NFC_STATE_READ:
				__NFCHandleRead(chan);
				break;
			case NFC_STATE_WRITE:
				__NFCHandleWrite(chan);
				break;
			case NFC_STATE_ABORT:
				__NFCHandleAbort(chan);
				break;
			case NFC_STATE_SEND_RAW_DATA:
				__NFCHandleRaw(chan);
				break;
			default:
				break;
			}

			// Return back to idle mode
			ctx->mode = NFC_MODE_IDLE;
		}
	}

	sint32 NFCGetMode(uint32 chan)
	{
		cemu_assert(chan < 2);

		NFCContext* ctx = &gNFCContexts[chan];

		if (!NFCIsInit(chan) || ctx->state == NFC_STATE_UNINITIALIZED)
		{
			return NFC_MODE_INVALID;
		}

		return ctx->mode;
	}

	sint32 NFCSetMode(uint32 chan, sint32 mode)
	{
		cemu_assert(chan < 2);

		NFCContext* ctx = &gNFCContexts[chan];

		if (!NFCIsInit(chan))
		{
			return NFC_MAKE_RESULT(NFC_RESULT_BASE_SET_MODE, NFC_RESULT_UNINITIALIZED);
		}

		if (ctx->state == NFC_STATE_UNINITIALIZED)
		{
			return NFC_MAKE_RESULT(NFC_RESULT_BASE_SET_MODE, NFC_RESULT_INVALID_STATE);
		}

		ctx->mode = mode;

		return NFC_RESULT_SUCCESS;
	}

	void NFCSetTagDetectCallback(uint32 chan, MPTR callback, void* context)
	{
		cemu_assert(chan < 2);

		NFCContext* ctx = &gNFCContexts[chan];
		ctx->tagDetectCallback = callback;
		ctx->tagDetectContext = context;
	}

	sint32 NFCAbort(uint32 chan, MPTR callback, void* context)
	{
		cemu_assert(chan < 2);

		NFCContext* ctx = &gNFCContexts[chan];

		if (!NFCIsInit(chan))
		{
			return NFC_MAKE_RESULT(NFC_RESULT_BASE_ABORT, NFC_RESULT_UNINITIALIZED);
		}

		if (ctx->state <= NFC_STATE_IDLE)
		{
			return NFC_MAKE_RESULT(NFC_RESULT_BASE_ABORT, NFC_RESULT_INVALID_STATE);
		}

		ctx->state = NFC_STATE_ABORT;
		ctx->abortCallback = callback;
		ctx->abortContext = context;

		return NFC_RESULT_SUCCESS;
	}

	sint32 __NFCConvertGetTagInfoResult(sint32 result)
	{
		if (result == NFC_MAKE_RESULT(NFC_RESULT_BASE_SEND_RAW_DATA, NFC_RESULT_NO_TAG))
		{
			return NFC_MAKE_RESULT(NFC_RESULT_BASE_GET_TAG_INFO, NFC_RESULT_TAG_INFO_TIMEOUT);
		}

		// TODO convert the rest of the results
		return result;
	}

	void __NFCGetTagInfoCallback(PPCInterpreter_t* hCPU)
	{
		ppcDefineParamU32(chan, 0);
		ppcDefineParamS32(error, 1);
		ppcDefineParamU32(responseSize, 2);
		ppcDefineParamPtr(responseData, void, 3);
		ppcDefineParamPtr(context, void, 4);

		NFCContext* ctx = &gNFCContexts[chan];

		error = __NFCConvertGetTagInfoResult(error);
		if (error == 0 && ctx->hasTagData)
		{
			// this is usually parsed from response data
			ctx->tagInfo->uidSize = sizeof(NFCUid);
			memcpy(ctx->tagInfo->uid, ctx->tag.image, ctx->tagInfo->uidSize);
			ctx->tagInfo->technology = NFC_TECHNOLOGY_A;
			ctx->tagInfo->protocol = NFC_PROTOCOL_T1T;            
		}

		PPCCoreCallback(ctx->getTagInfoCallback, chan, error, ctx->tagInfo.GetPtr(), context);
		osLib_returnFromFunction(hCPU, 0);
	}

	sint32 NFCGetTagInfo(uint32 chan, uint32 discoveryTimeout, MPTR callback, void* context)
	{
		cemu_assert(chan < 2);

		// Forward this request to nn_nfp, if the title initialized it
		// TODO integrate nn_nfp/ntag/nfc
		if (nnNfp_isInitialized())
		{
			return nn::nfp::NFCGetTagInfo(chan, discoveryTimeout, callback, context);
		}

		NFCContext* ctx = &gNFCContexts[chan];

		ctx->getTagInfoCallback = callback;

		sint32 result = NFCSendRawData(chan, true, discoveryTimeout, 1000U, 0, 0, nullptr, RPLLoader_MakePPCCallable(__NFCGetTagInfoCallback), context);
		return __NFCConvertGetTagInfoResult(result);
	}

	sint32 NFCSendRawData(uint32 chan, bool startDiscovery, uint32 discoveryTimeout, uint32 commandTimeout, uint32 commandSize, uint32 responseSize, void* commandData, MPTR callback, void* context)
	{
		cemu_assert(chan < 2);

		NFCContext* ctx = &gNFCContexts[chan];

		if (!NFCIsInit(chan))
		{
			return NFC_MAKE_RESULT(NFC_RESULT_BASE_SEND_RAW_DATA, NFC_RESULT_UNINITIALIZED);
		}

		// Only allow discovery
		if (!startDiscovery)
		{
			return NFC_MAKE_RESULT(NFC_RESULT_BASE_SEND_RAW_DATA, NFC_RESULT_INVALID_MODE);
		}

		if (NFCGetMode(chan) == NFC_MODE_ACTIVE && NFCSetMode(chan, NFC_MODE_IDLE) < 0)
		{
			return NFC_MAKE_RESULT(NFC_RESULT_BASE_SEND_RAW_DATA, NFC_RESULT_INVALID_MODE);
		}

		if (ctx->state != NFC_STATE_IDLE)
		{
			return NFC_MAKE_RESULT(NFC_RESULT_BASE_SEND_RAW_DATA, NFC_RESULT_INVALID_STATE);
		}

		ctx->state = NFC_STATE_SEND_RAW_DATA;
		ctx->rawCallback = callback;
		ctx->rawContext = context;

		NFC_SET_DISCOVERY(ctx, discoveryTimeout);

		return NFC_RESULT_SUCCESS;
	}

	sint32 NFCRead(uint32 chan, uint32 discoveryTimeout, NFCUid* uid, NFCUid* uidMask, MPTR callback, void* context)
	{
		cemu_assert(chan < 2);

		NFCContext* ctx = &gNFCContexts[chan];

		if (!NFCIsInit(chan))
		{
			return NFC_MAKE_RESULT(NFC_RESULT_BASE_READ, NFC_RESULT_UNINITIALIZED);
		}

		if (NFCGetMode(chan) == NFC_MODE_ACTIVE && NFCSetMode(chan, NFC_MODE_IDLE) < 0)
		{
			return NFC_MAKE_RESULT(NFC_RESULT_BASE_READ, NFC_RESULT_INVALID_MODE);
		}

		if (ctx->state != NFC_STATE_IDLE)
		{
			return NFC_MAKE_RESULT(NFC_RESULT_BASE_READ, NFC_RESULT_INVALID_STATE);
		}

		ctx->state = NFC_STATE_READ;
		ctx->readCallback = callback;
		ctx->readContext = context;

		NFC_SET_DISCOVERY(ctx, discoveryTimeout);

		memcpy(&ctx->filter.uid, uid, sizeof(*uid));
		memcpy(&ctx->filter.mask, uidMask, sizeof(*uidMask));

		return NFC_RESULT_SUCCESS;
	}

	sint32 NFCWrite(uint32 chan, uint32 discoveryTimeout, NFCUid* uid, NFCUid* uidMask, uint32 size, void* data, MPTR callback, void* context)
	{
		cemu_assert(chan < 2);

		NFCContext* ctx = &gNFCContexts[chan];

		if (!NFCIsInit(chan))
		{
			return NFC_MAKE_RESULT(NFC_RESULT_BASE_WRITE, NFC_RESULT_UNINITIALIZED);
		}

		if (NFCGetMode(chan) == NFC_MODE_ACTIVE && NFCSetMode(chan, NFC_MODE_IDLE) < 0)
		{
			return NFC_MAKE_RESULT(NFC_RESULT_BASE_WRITE, NFC_RESULT_INVALID_MODE);
		}

		if (ctx->state != NFC_STATE_IDLE)
		{
			return NFC_MAKE_RESULT(NFC_RESULT_BASE_WRITE, NFC_RESULT_INVALID_STATE);
		}

		// The rw area, which the tag's NDEF message is made of when written
		ctx->writeSize = size;
		memcpy(ctx->writeData, data, std::min<uint32>(size, NFC_TAG_V0_AREA_MAX));

		ctx->state = NFC_STATE_WRITE;
		ctx->writeCallback = callback;
		ctx->writeContext = context;

		NFC_SET_DISCOVERY(ctx, discoveryTimeout);

		memcpy(&ctx->filter.uid, uid, sizeof(*uid));
		memcpy(&ctx->filter.mask, uidMask, sizeof(*uidMask));

		return NFC_RESULT_SUCCESS;
	}

	class : public COSModule
	{
		public:
		std::string_view GetName() override
		{
			return "nfc";
		}

		void RPLMapped() override
		{
			cafeExportRegister("nfc", NFCInit, LogType::NFC);
			cafeExportRegister("nfc", NFCInitEx, LogType::NFC);
			cafeExportRegister("nfc", NFCShutdown, LogType::NFC);
			cafeExportRegister("nfc", NFCIsInit, LogType::NFC);
			cafeExportRegister("nfc", NFCProc, LogType::NFC);
			cafeExportRegister("nfc", NFCGetMode, LogType::NFC);
			cafeExportRegister("nfc", NFCSetMode, LogType::NFC);
			cafeExportRegister("nfc", NFCSetTagDetectCallback, LogType::NFC);
			cafeExportRegister("nfc", NFCGetTagInfo, LogType::NFC);
			cafeExportRegister("nfc", NFCSendRawData, LogType::NFC);
			cafeExportRegister("nfc", NFCAbort, LogType::NFC);
			cafeExportRegister("nfc", NFCRead, LogType::NFC);
			cafeExportRegister("nfc", NFCWrite, LogType::NFC);
		};
	}s_COSnfcModule;

	COSModule* GetModule()
	{
		return &s_COSnfcModule;
	}

	bool TouchTagFromFile(const fs::path& filePath, uint32* nfcError)
	{
		// Forward this request to nn_nfp, if the title initialized it
		// TODO integrate nn_nfp/ntag/nfc
		if (nnNfp_isInitialized())
		{
			return nnNfp_touchNfcTagFromFile(filePath, nfcError);
		}

		MappedFile nfcData(filePath);
		if (!nfcData.opened())
		{
			*nfcError = NFC_TOUCH_TAG_ERROR_NO_ACCESS;
			return false;
		}
		if (nfcData.size() != NFC_V0_TAG_SIZE || !nfc_tag_v0_valid((const uint8*)nfcData.data()))
		{
			*nfcError = NFC_TOUCH_TAG_ERROR_INVALID_FILE_FORMAT;
			return false;
		}
		if (!__NFCPutTouchedTag(nfcData.data(), &filePath, 0))
		{
			*nfcError = NFC_TOUCH_TAG_ERROR_NO_ACCESS;
			return false;
		}

		*nfcError = NFC_TOUCH_TAG_ERROR_NONE;
		return true;
	}

	bool WantsTag()
	{
		return retro_atomic_load_acquire_int(&s_wantsTag) != 0;
	}

	int TouchTag(const uint8* data, uint32 size, uint32 serial)
	{
		if (size != NFC_V0_TAG_SIZE || !nfc_tag_v0_valid(data))
			return -1;
		return __NFCPutTouchedTag(data, nullptr, serial) ? 1 : 0;
	}

	bool TakeWrittenTag(uint8* data, uint32* serial)
	{
		if (!mailbox_begin_take(&s_writeMailbox))
			return false;
		memcpy(data, s_writtenTag, NFC_V0_TAG_SIZE);
		*serial = s_writtenSerial;
		mailbox_end_take(&s_writeMailbox);
		return true;
	}
}
