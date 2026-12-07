#pragma once

#include "cJSON.h"

// Hardware introspection payload for the `get_hardware` command.
//
// This is deliberately separate from the periodic `status` push: the chip,
// flash, partition table, framework version and filesystem layout only change
// on reboot, so they are fetched once per WebSocket connection.
//
// Returns a freshly allocated object; the caller owns it.
cJSON *hardware_snapshot(void);