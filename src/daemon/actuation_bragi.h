#ifndef ACTUATION_BRAGI_H
#define ACTUATION_BRAGI_H

#include "includes.h"
#include "device.h"

// Magnetic switch commands. keyindex is the Bragi key ID; keys without magnetic switches are ignored.
// actuation <key>:<tenths_mm>                          (1..40)
// actuation clear                                      (keyindex -1, drops all settings of the mode)
void cmd_actuation_bragi(usbdevice* kb, usbmode* mode, int dummy, int keyindex, const char* parameter);
// rapidtrigger <key>:off
// rapidtrigger <key>:on|standard|continuous[,<press>[,<release>]]   (tenths of a mm, 1..10)
void cmd_rapidtrigger_bragi(usbdevice* kb, usbmode* mode, int dummy, int keyindex, const char* parameter);

// Sends the current mode's actuation and Rapid Trigger settings to the device if they changed
// Returns 0 on success
int updateactuation_bragi(usbdevice* kb, int force);

#endif // ACTUATION_BRAGI_H
