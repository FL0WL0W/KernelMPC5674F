#include "WatchdogBoard.h"
#include "MPC5xxxSPIService.h"
#include "ON20845-007Device.h"

using namespace MPC5xxx;

namespace
{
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

	E92::ON20845_007Device* watchdog;
}

void InitializeExternalWatchdog()
{
	// Route DSPI-D to the PMIC even when BAM enters the kernel directly.
	SIU.PCR[106U].R = 0x0A04U; // PCS0_D
	SIU.PCR[470U].R = 0x0A04U; // SCK_D
	SIU.PCR[471U].R = 0x0A14U; // SOUT_D
	SIU.PCR[472U].R = 0x0914U; // SIN_D

	static MPC5xxxSPIService spi(&DSPI_D, ON20845Configuration, 0U, 0U);
	static E92::ON20845_007Device device(spi);
	watchdog = &device;
}

void PollExternalWatchdog()
{
	MPC5xxxSPIService::Service(&DSPI_D);
}

void FeedExternalWatchdog()
{
	watchdog->ServiceWatchdog();
}
