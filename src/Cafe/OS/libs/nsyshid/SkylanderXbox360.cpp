#include "SkylanderXbox360.h"

namespace nsyshid
{
	#ifdef HAS_LIBUSB
	SkylanderXbox360PortalLibusb::SkylanderXbox360PortalLibusb(std::shared_ptr<Device> usbPortal)
		: Device(0x1430, 0x0150, 1, 2, 0)
	{
		m_IsOpened = false;
		m_usbPortal = std::static_pointer_cast<backend::libusb::DeviceLibusb>(usbPortal);
	}

	bool SkylanderXbox360PortalLibusb::Open()
	{
		return m_usbPortal->Open();
	}

	void SkylanderXbox360PortalLibusb::Close()
	{
		return m_usbPortal->Close();
	}

	bool SkylanderXbox360PortalLibusb::IsOpened()
	{
		return m_usbPortal->IsOpened();
	}

	// Each transfer goes through the portal behind its header (sky_x360.c), in
	// a buffer of the call's own: nothing allocated as the title talks to it

	Device::ReadResult SkylanderXbox360PortalLibusb::Read(ReadMessage* message)
	{
		// a read of at most 32 bytes, the header's two included
		uint8 xboxData[32];
		const uint32 length = std::min<uint32>(sizeof(xboxData), message->length + SKY_X360_HEADER);
		const uint32 payload = length - SKY_X360_HEADER;
		std::memset(xboxData, 0, sizeof(xboxData));
		sky_x360_frame_data(message->data, std::min<uint32>(payload, message->length), xboxData, sizeof(xboxData));

		ReadMessage xboxMessage(xboxData, length, 0);
		auto result = m_usbPortal->Read(&xboxMessage);

		// what is past the read's own bytes zero, never read beyond them
		std::memcpy(message->data, xboxData + SKY_X360_HEADER, std::min<uint32>(payload, message->length));
		if (message->length > payload)
			std::memset(message->data + payload, 0, message->length - payload);
		message->bytesRead = xboxMessage.bytesRead;

		return result;
	}

	// Use InterruptTransfer instead of ControlTransfer
	bool SkylanderXbox360PortalLibusb::SetReport(ReportMessage* message)
	{
		if (message->length >= 2 && message->data[0] == 'M' && message->data[1] == 0x01) // Enables Speaker
			g72x_init_state(&m_state);

		uint8 xboxData[SKY_X360_HEADER + 256];
		const size_t length = sky_x360_frame_data(message->data, message->length, xboxData, sizeof(xboxData));
		if (!length)
			return false;

		WriteMessage xboxMessage(xboxData, (uint32)length, 0);
		auto result = m_usbPortal->Write(&xboxMessage);

		std::memcpy(message->data, xboxData + SKY_X360_HEADER, message->length);

		return result == WriteResult::Success;
	}

	Device::WriteResult SkylanderXbox360PortalLibusb::Write(WriteMessage* message)
	{
		// the speaker's PCM, as G.721 a quarter of its size, a transfer for
		// each SKY_X360_AUDIO_PCM of it; the codes back where the PCM was
		uint8 xboxData[SKY_X360_HEADER + SKY_X360_AUDIO_PCM / 4];
		const uint32 pcmLength = message->length & ~3u;
		WriteResult result = WriteResult::Success;
		sint32 written = 0;
		for (uint32 at = 0; at < pcmLength; at += SKY_X360_AUDIO_PCM)
		{
			const uint32 chunk = std::min<uint32>(SKY_X360_AUDIO_PCM, pcmLength - at);
			const size_t length = sky_x360_frame_audio(&m_state, message->data + at, chunk, xboxData, sizeof(xboxData));
			WriteMessage xboxMessage(xboxData, (uint32)length, 0);
			result = m_usbPortal->Write(&xboxMessage);
			std::memcpy(message->data + at / 4, xboxData + SKY_X360_HEADER, chunk / 4);
			written += xboxMessage.bytesWritten - SKY_X360_HEADER;
			if (result != WriteResult::Success)
				break;
		}
		message->bytesWritten = written;
		return result;
	}

	bool SkylanderXbox360PortalLibusb::GetDescriptor(uint8 descType, uint8 descIndex, uint16 lang, uint8* output, uint32 outputMaxLength)
	{
		uint8 configurationDescriptor[0x29];

		uint8* currentWritePtr;

		// configuration descriptor
		currentWritePtr = configurationDescriptor + 0;
		*(uint8*)(currentWritePtr + 0) = 9;			// bLength
		*(uint8*)(currentWritePtr + 1) = 2;			// bDescriptorType
		*(uint16be*)(currentWritePtr + 2) = 0x0029; // wTotalLength
		*(uint8*)(currentWritePtr + 4) = 1;			// bNumInterfaces
		*(uint8*)(currentWritePtr + 5) = 1;			// bConfigurationValue
		*(uint8*)(currentWritePtr + 6) = 0;			// iConfiguration
		*(uint8*)(currentWritePtr + 7) = 0x80;		// bmAttributes
		*(uint8*)(currentWritePtr + 8) = 0xFA;		// MaxPower
		currentWritePtr = currentWritePtr + 9;
		// interface descriptor
		*(uint8*)(currentWritePtr + 0) = 9;	   // bLength
		*(uint8*)(currentWritePtr + 1) = 0x04; // bDescriptorType
		*(uint8*)(currentWritePtr + 2) = 0;	   // bInterfaceNumber
		*(uint8*)(currentWritePtr + 3) = 0;	   // bAlternateSetting
		*(uint8*)(currentWritePtr + 4) = 2;	   // bNumEndpoints
		*(uint8*)(currentWritePtr + 5) = 3;	   // bInterfaceClass
		*(uint8*)(currentWritePtr + 6) = 0;	   // bInterfaceSubClass
		*(uint8*)(currentWritePtr + 7) = 0;	   // bInterfaceProtocol
		*(uint8*)(currentWritePtr + 8) = 0;	   // iInterface
		currentWritePtr = currentWritePtr + 9;
		// HID descriptor
		*(uint8*)(currentWritePtr + 0) = 9;			// bLength
		*(uint8*)(currentWritePtr + 1) = 0x21;		// bDescriptorType
		*(uint16be*)(currentWritePtr + 2) = 0x0111; // bcdHID
		*(uint8*)(currentWritePtr + 4) = 0x00;		// bCountryCode
		*(uint8*)(currentWritePtr + 5) = 0x01;		// bNumDescriptors
		*(uint8*)(currentWritePtr + 6) = 0x22;		// bDescriptorType
		*(uint16be*)(currentWritePtr + 7) = 0x001D; // wDescriptorLength
		currentWritePtr = currentWritePtr + 9;
		// endpoint descriptor 1
		*(uint8*)(currentWritePtr + 0) = 7;			// bLength
		*(uint8*)(currentWritePtr + 1) = 0x05;		// bDescriptorType
		*(uint8*)(currentWritePtr + 2) = 0x81;		// bEndpointAddress
		*(uint8*)(currentWritePtr + 3) = 0x03;		// bmAttributes
		*(uint16be*)(currentWritePtr + 4) = 0x0040; // wMaxPacketSize
		*(uint8*)(currentWritePtr + 6) = 0x01;		// bInterval
		currentWritePtr = currentWritePtr + 7;
		// endpoint descriptor 2
		*(uint8*)(currentWritePtr + 0) = 7;			// bLength
		*(uint8*)(currentWritePtr + 1) = 0x05;		// bDescriptorType
		*(uint8*)(currentWritePtr + 2) = 0x02;		// bEndpointAddress
		*(uint8*)(currentWritePtr + 3) = 0x03;		// bmAttributes
		*(uint16be*)(currentWritePtr + 4) = 0x0040; // wMaxPacketSize
		*(uint8*)(currentWritePtr + 6) = 0x01;		// bInterval
		currentWritePtr = currentWritePtr + 7;

		cemu_assert_debug((currentWritePtr - configurationDescriptor) == 0x29);

		memcpy(output, configurationDescriptor,
			   std::min<uint32>(outputMaxLength, sizeof(configurationDescriptor)));
		return true;
	}

	bool SkylanderXbox360PortalLibusb::SetIdle(uint8 ifIndex,
											   uint8 reportId,
											   uint8 duration)
	{
		return true;
	}

	bool SkylanderXbox360PortalLibusb::SetProtocol(uint8 ifIndex, uint8 protocol)
	{
		return true;
	}
	#endif
} // namespace nsyshid
