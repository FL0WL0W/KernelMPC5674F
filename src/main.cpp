#include "MPC56xxSystemClockService.h"
#include "MPC5xxxFlexCAN2Service.h"
#include "MPC5674FFlashService.h"
#include "WatchdogBoard.h"
#include "UDSService.h"

#include <cstddef>
#include <cstdint>

using namespace EmbeddedIOServices;
using namespace MPC5xxx;

#if defined(ECU_E92)
extern "C" [[noreturn]] void ExitToBootloaderUploadRoutine();
#endif

namespace
{
	constexpr std::uint32_t LoopPeriodTimebaseTicks = 3200000U;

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

	InitializeExternalWatchdog();

    MPC5xxxFlexCAN2Service::Initialize(CAN_A, CANBaudRate::Kbps500, 0U);
	ICommunicationService* const isotp = MPC5xxxFlexCAN2Service::Instance().GetISOTPService(
		{0x7E0U, 0U},
		{0x7E8U, 0U});
	const E92::UDSMemoryRegion udsReadRegions[] = {
#if defined(ECU_GPEC2A)
		{0x00000000U, 0x00400000U, true},
#else
		{0x00000000U, 0x0001FFF8U, true},
		{0x00020000U, 0x0000FFF8U, true},
		{0x00030000U, 0x003D0000U, true},
#endif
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
#if defined(ECU_E92)
		ExitToBootloaderUploadRoutine,
#else
		{},
#endif
		[&flashService](std::uint8_t subFunction,
			std::uint16_t routineIdentifier,
			const std::uint8_t* optionRecord,
			std::size_t optionRecordLength,
			EmbeddedIOServices::ICommunicationService *sendService) {
			return flashService.HandleRoutineControl(
				subFunction,
				routineIdentifier,
				optionRecord,
				optionRecordLength,
				sendService);
		});
	bool resetAcknowledged = false;
	uds.SetResetHandler([&] {
		if (!flashService.Ready() || !isotp->Ready()) return false;
		const CANData_t reply{{2U, 0x51U, 0x03U}};
		MPC5xxxFlexCAN2Service::Instance().Send(
			{0x7E8U, 0U}, reply, 3U, [&] { resetAcknowledged = true; });
		return true;
	});

	const uint8_t readyResponse[] = {0x99};
	if (isotp->Ready())
		isotp->Send(readyResponse, 1U);

	std::uint32_t loopStart = ReadTimebase();
	while (true)
	{
		MPC5xxxFlexCAN2Service::PollFlexCAN(CAN_A);
		if (resetAcknowledged)
		{
			asm volatile("sync" ::: "memory");
			*reinterpret_cast<volatile std::uint32_t*>(0xc3f90010U) = 0x80000000U;
			asm volatile("sync" ::: "memory");
			for (;;) asm volatile("" ::: "memory");
		}
		PollExternalWatchdog();

		const std::uint32_t now = ReadTimebase();
		flashService.Service(now, isotp->Ready());
		if (static_cast<std::uint32_t>(now - loopStart) <
			LoopPeriodTimebaseTicks)
			continue;

		loopStart = now;
		ServiceCoreWatchdog();
		FeedExternalWatchdog();
	}
}
