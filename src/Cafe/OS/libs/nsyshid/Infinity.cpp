#include "Infinity.h"

#include "nsyshid.h"
#include "Backend.h"

namespace nsyshid
{
	InfinityBaseDevice::InfinityBaseDevice()
		: Device(0x0E6F, 0x0129, 1, 2, 0)
	{
		m_IsOpened = false;
	}

	bool InfinityBaseDevice::Open()
	{
		if (!IsOpened())
		{
			m_IsOpened = true;
		}
		return true;
	}

	void InfinityBaseDevice::Close()
	{
		if (IsOpened())
		{
			m_IsOpened = false;
		}
	}

	bool InfinityBaseDevice::IsOpened()
	{
		return m_IsOpened;
	}

	Device::ReadResult InfinityBaseDevice::Read(ReadMessage* message)
	{
		uint8 status[PORTAL_INF_REPLY];
		if (!portal_inf_read(status))
			return Device::ReadResult::Error;
		memcpy(message->data, status, std::min<uint32>(message->length, PORTAL_INF_REPLY));
		message->bytesRead = message->length;
		message->completeAfterUs = 1000; // the base's report interval
		return Device::ReadResult::Success;
	}

	Device::WriteResult InfinityBaseDevice::Write(WriteMessage* message)
	{
		portal_inf_submit(message->data, message->length);
		message->bytesWritten = message->length;
		return Device::WriteResult::Success;
	}

	bool InfinityBaseDevice::GetDescriptor(uint8 descType,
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

	bool InfinityBaseDevice::SetIdle(uint8 ifIndex,
										 uint8 reportId,
										 uint8 duration)
	{
		return true;
	}

	bool InfinityBaseDevice::SetProtocol(uint8 ifIndex, uint8 protocol)
	{
		return true;
	}

	bool InfinityBaseDevice::SetReport(ReportMessage* message)
	{
		return true;
	}
} // namespace nsyshid
