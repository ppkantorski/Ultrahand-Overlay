// SPDX-License-Identifier: GPL-2.0-only
// Switch 2 native stubs for Switch 1 RCM/Hekate/ams_bpc payload reboot helpers.
// Switch 2 power transitions use verified spsm cmd 3 (spsmShutdown) and cmd 10 (PutSleep).
#ifdef __SWITCH2__
#include "payload.hpp"


namespace Payload {

void StageUsbPdTeardown() {}
HekateConfigList LoadHekateConfigList() { return {}; }
HekateConfigList LoadIniConfigList() { return {}; }
PayloadConfigList LoadPayloadList() { return {}; }
bool RebootToHekate() { return false; }
bool RebootToHekateConfig(HekateConfig const&, bool const) { return false; }
bool RebootToHekateUMS(UmsTarget const) { return false; }
bool RebootToHekateMenu() { return false; }
bool RebootToPayload(PayloadConfig const&) { return false; }

} // namespace Payload

#endif // __SWITCH2__
