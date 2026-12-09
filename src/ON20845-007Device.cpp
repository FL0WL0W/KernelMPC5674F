#include "ON20845-007Device.h"

#include <cstddef>

namespace E92
{
	bool ON20845_007Device::SendCommand(
		std::uint8_t first,
		std::uint8_t second)
	{
		if (_commandPending)
			return false;
		_commandBuffer[0] = first;
		_commandBuffer[1] = second;
		_commandPending = true;
		if (_service.Transfer(
				_commandBuffer,
				nullptr,
				sizeof(_commandBuffer),
				[this]() { _commandPending = false; }))
			return true;
		_commandPending = false;
		return false;
	}

	void ON20845_007Device::ServiceWatchdog()
	{
		// The periodic watchdog is best-effort and non-blocking.
		if (!_service.Ready())
			return;

		static std::uint16_t message[] = {
			0x62A0U, 0x0000U, 0x0000U,
			0x6140U, 0x0000U, 0x0000U,
		};
		
		_service.Transfer(
			reinterpret_cast< std::uint8_t *>(message),
			nullptr,
			6,
			nullptr);
		_service.Transfer(
			reinterpret_cast< std::uint8_t *>(message) + 6,
			nullptr,
			6,
			nullptr);

	}

	void ON20845_007Device::SendGroup5Base()
	{
		SendCommand(0x6AU, 0x0CU);
	}

	void ON20845_007Device::SendGroup5Enabled()
	{
		SendCommand(0x6AU, 0x2CU);
	}

	void ON20845_007Device::SendGroup4()
	{
		SendCommand(0x00U, 0x00U);
	}

	void ON20845_007Device::SendGroup6(std::uint8_t control)
	{
		SendCommand(0x80U, control);
	}

	void ON20845_007Device::SendOutputConfiguration()
	{
		SendGroup6(0xFCU);
	}
}
