#include "MPC56xxSystemClockService.h"
#include "MPC5xxxFlexCAN2Service.h"
#include "MPC5xxxSPIService.h"
#include "MPC5674FFlashService.h"
#include "ON20845-007Device.h"
#include "UDSService.h"

#include <cstddef>
#include <cstdint>

using namespace EmbeddedIOServices;
using namespace MPC5xxx;

extern "C" [[noreturn]] void ExitToBootloaderUploadRoutine();

namespace
{
	constexpr std::uint32_t LoopPeriodTimebaseTicks = 3200000U;
	constexpr MPC5xxxSPIServiceConfiguration ON20845Configuration = {
		0U,
		4800000U,
		16U,
		SPIClockPolarity::IdleLow,
		SPIClockPhase::CaptureOnLeadingEdge,
		500U,
		1500U,
		3000U,
		false,
		false,
	};

	std::uint32_t ReadTimebase()
	{
		std::uint32_t value;
		asm volatile("mftb %0" : "=r"(value));
		return value;
	}

	void ServiceCoreWatchdog()
	{
		const std::uint32_t watchdogService = 0x40000000U;
		asm volatile(
			"isync\n"
			"mtspr 336, %0\n"
			"isync\n"
			:
			: "r"(watchdogService)
			: "memory");
	}
}

extern "C" int main()
{
	asm("wrteei 0");

	MPC56xxSystemClockService::Initialize(8000000U, 256000000U);

	// BAM disables FlexCAN and returns these pads to GPIO before handoff.
	// Own the CAN-A routing rather than inheriting it from the stock loader.
	SIU.PCR[83U].R = 0x060CU; // CNTXA: primary function, push-pull output.
	SIU.PCR[84U].R = 0x0500U; // CNRXA: primary function, input enabled.

	// Route DSPI-D to the PMIC even when BAM enters the kernel directly.
	SIU.PCR[106U].R = 0x0A04U; // PCS0_D
	SIU.PCR[470U].R = 0x0A04U; // SCK_D
	SIU.PCR[471U].R = 0x0A14U; // SOUT_D
	SIU.PCR[472U].R = 0x0914U; // SIN_D

	MPC5xxxSPIService on20845SPI(&DSPI_D, ON20845Configuration, 0U, 0U);
	E92::ON20845_007Device on20845(on20845SPI);

    MPC5xxxFlexCAN2Service::Initialize(CAN_A, CANBaudRate::Kbps500, 0U);
	ICommunicationService* const isotp = MPC5xxxFlexCAN2Service::Instance().GetISOTPService(
		{0x7E0U, 0U},
		{0x7E8U, 0U});
	const E92::UDSMemoryRegion udsReadRegions[] = {
		{0x00000000U, 0x0001FFF8U, true},
		{0x00020000U, 0x0000FFF8U, true},
		{0x00030000U, 0x003D0000U, true},
		{0x00EFC000U, 0x00004000U, true},
		{0x00FFC000U, 0x00004000U, true},
		{0x40000000U, 0x00040000U, false},
	};
	const E92::UDSMemoryRegion udsWriteRegions[] = {
		{0x00000000U, 0x00400000U, true},
		{0x40000000U, 0x00040000U, false},
	};
	E92::MPC5674FFlashService flashService;
	E92::UDSService uds(
		*isotp,
		udsReadRegions,
		sizeof(udsReadRegions) / sizeof(udsReadRegions[0]),
		udsWriteRegions,
		sizeof(udsWriteRegions) / sizeof(udsWriteRegions[0]),
		[&flashService](std::uint32_t address,
			const std::uint8_t* data,
			std::size_t length,
			E92::UDSFlashWriteCompletion completion) {
			return flashService.QueueWrite(address, data, length, completion);
		},
		ExitToBootloaderUploadRoutine,
		[&flashService](std::uint8_t subFunction,
			std::uint16_t routineIdentifier,
			const std::uint8_t* optionRecord,
			std::size_t optionRecordLength,
			const communication_send_callback_t& send) {
			return flashService.HandleRoutineControl(
				subFunction,
				routineIdentifier,
				optionRecord,
				optionRecordLength,
				send);
		});
	(void)uds;

	const uint8_t readyResponse[] = {0x99};
	if (isotp->Ready())
		isotp->Send(readyResponse, 1U);

	std::uint32_t loopStart = ReadTimebase();
	while (true)
	{
		MPC5xxxFlexCAN2Service::PollFlexCAN(CAN_A);
		MPC5xxxSPIService::Service(&DSPI_D);

		const std::uint32_t now = ReadTimebase();
		flashService.Service(now, isotp->Ready());
		if (static_cast<std::uint32_t>(now - loopStart) <
			LoopPeriodTimebaseTicks)
			continue;

		loopStart = now;
		ServiceCoreWatchdog();
		on20845.ServiceWatchdog();
	}
}
