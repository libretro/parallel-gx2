#pragma once
#include "Cafe/OS/RPL/COSModule.h"

namespace nn::nfp
{
	uint32 NFCGetTagInfo(uint32 index, uint32 timeout, MPTR functionPtr, void* userParam);

	COSModule* GetModule();
}

void nnNfp_load();
void nnNfp_update();

bool nnNfp_isInitialized();
bool nnNfp_touchNfcTagFromFile(const fs::path& filePath, uint32* nfcError);

// For the frontend's NFC reader (src/libretro/nfc_bridge.h), from the host's
// side: whether the title looks for a tag and has none; a tag's octets
// touched to it (1 taken, 0 not now, -1 no amiibo); and the amiibo it wrote
// since the last call, sizeof(AmiiboRawNFCData) (532) octets, with the
// serial it was touched with
#define NNNFP_TAG_SIZE 532
bool nnNfp_wantsTag();
int nnNfp_touchNfcTag(const uint8* data, uint32 size, uint32 serial);
bool nnNfp_takeWrittenTag(uint8* data, uint32* serial);

#define NFP_STATE_NONE			(0)
#define NFP_STATE_INIT			(1)
#define NFP_STATE_RW_SEARCH		(2)
#define NFP_STATE_RW_ACTIVE		(3)
#define NFP_STATE_RW_DEACTIVE	(4)
#define NFP_STATE_RW_MOUNT		(5)
#define NFP_STATE_UNEXPECTED	(6)
#define NFP_STATE_RW_MOUNT_ROM	(7)
