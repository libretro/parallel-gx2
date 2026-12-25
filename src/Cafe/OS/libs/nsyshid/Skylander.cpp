#include "Skylander.h"

#include "nsyshid.h"
#include "Backend.h"

#include "audio/IAudioAPI.h"
#include "config/CemuConfig.h"

namespace nsyshid
{
	SkylanderPortalDevice::SkylanderPortalDevice()
		: Device(0x1430, 0x0150, 1, 2, 0)
	{
		m_IsOpened = false;
	}

	bool SkylanderPortalDevice::Open()
	{
		if (!IsOpened())
		{
			m_IsOpened = true;
		}
		return true;
	}

	void SkylanderPortalDevice::Close()
	{
		if (IsOpened())
		{
			m_IsOpened = false;
		}
	}

	bool SkylanderPortalDevice::IsOpened()
	{
		return m_IsOpened;
	}

	Device::ReadResult SkylanderPortalDevice::Read(ReadMessage* message)
	{
		uint8 status[PORTAL_SKY_REPLY];
		portal_sky_read(status);
		memcpy(message->data, status, std::min<uint32>(message->length, PORTAL_SKY_REPLY));
		message->bytesRead = message->length;
		// the portal answers an interrupt read every 10 ms
		message->completeAfterUs = 10000;
		return Device::ReadResult::Success;
	}

	Device::WriteResult SkylanderPortalDevice::Write(WriteMessage* message)
	{
		// 32 samples of 16-bit mono a packet
		if (message->length != 64)
			return Device::WriteResult::Error;

		bool haveAudio;
		{
			AudioDevicesUse devices;
			haveAudio = devices && g_portalAudio;
		}
		if (!haveAudio)
		{
			// Portal audio is mono channel, 16 bit audio.
			// Audio is unsigned 16 bit, supplied as 64 bytes which is 32 samples per block
			AudioDevicesChange change;
			if (!g_portalAudio)
				g_portalAudio = IAudioAPI::CreateDeviceFromConfig(IAudioAPI::AudioType::Portal, 8000, 32, 16);
		}
		sint16 mono_samples[32];
		for (unsigned int i = 0; i < 32; ++i)
		{
			sint16 sample = static_cast<uint16>(message->data[i * 2 + 1]) << 8 | static_cast<uint16>(message->data[i * 2]);
			mono_samples[i] = sample;
		}
		{
			AudioDevicesUse devices;
			if (devices && g_portalAudio)
				g_portalAudio->FeedBlock(mono_samples);
		}
		message->bytesWritten = message->length;
		return Device::WriteResult::Success;
	}

	bool SkylanderPortalDevice::GetDescriptor(uint8 descType,
											  uint8 descIndex,
											  uint16 lang,
											  uint8* output,
											  uint32 outputMaxLength)
	{
		uint8 configurationDescriptor[HID_PORTAL_DESCRIPTOR];
		hid_portal_descriptor(configurationDescriptor);
		memcpy(output, configurationDescriptor,
			   std::min<uint32>(outputMaxLength, sizeof(configurationDescriptor)));
		return true;
	}

	bool SkylanderPortalDevice::SetIdle(uint8 ifIndex,
										uint8 reportId,
										uint8 duration)
	{
		return true;
	}

	bool SkylanderPortalDevice::SetProtocol(uint8 ifIndex, uint8 protocol)
	{
		return true;
	}

	bool SkylanderPortalDevice::SetReport(ReportMessage* message)
	{
		portal_sky_submit(message->data, message->length);
		message->completeAfterUs = 1000;
		return true;
	}
} // namespace nsyshid
