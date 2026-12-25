#include "Dimensions.h"

#include "nsyshid.h"
#include "Backend.h"


namespace nsyshid
{
	DimensionsToypadDevice::DimensionsToypadDevice()
		: Device(0x0E6F, 0x0241, 1, 2, 0)
	{
		m_IsOpened = false;
	}

	bool DimensionsToypadDevice::Open()
	{
		if (!IsOpened())
		{
			m_IsOpened = true;
		}
		return true;
	}

	void DimensionsToypadDevice::Close()
	{
		if (IsOpened())
		{
			m_IsOpened = false;
		}
	}

	bool DimensionsToypadDevice::IsOpened()
	{
		return m_IsOpened;
	}

	Device::ReadResult DimensionsToypadDevice::Read(ReadMessage* message)
	{
		uint8 status[PORTAL_DIM_REPLY];
		if (!portal_dim_read(status))
			return Device::ReadResult::Error;
		memcpy(message->data, status, std::min<uint32>(message->length, PORTAL_DIM_REPLY));
		message->bytesRead = message->length;
		return Device::ReadResult::Success;
	}

	Device::WriteResult DimensionsToypadDevice::Write(WriteMessage* message)
	{
		if (message->length != 32)
			return Device::WriteResult::Error;

		portal_dim_submit(message->data, 32);
		message->bytesWritten = message->length;
		return Device::WriteResult::Success;
	}

	bool DimensionsToypadDevice::GetDescriptor(uint8 descType,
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

	bool DimensionsToypadDevice::SetIdle(uint8 ifIndex,
										 uint8 reportId,
										 uint8 duration)
	{
		return true;
	}

	bool DimensionsToypadDevice::SetProtocol(uint8 ifIndex, uint8 protocol)
	{
		cemuLog_log(LogType::Force, "Toypad Protocol");
		return true;
	}

	bool DimensionsToypadDevice::SetReport(ReportMessage* message)
	{
		cemuLog_log(LogType::Force, "Toypad Report");
		return true;
	}
} // namespace nsyshid
