#pragma once

// Advertise the web UI over mDNS (http://<hostname>.local) using the active
// hostname/instance name from settings.
//
// Named "mdns_service" so this header does not shadow the Espressif mDNS
// component's own `mdns.h`.
void mdns_service_start(void);
