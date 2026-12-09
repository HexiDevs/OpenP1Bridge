# OpenP1Bridge

<p align="center">
  <img src="photos/openp1bridge-thumbnail.png" alt="OpenP1Bridge" width="100%">
</p>

OpenP1Bridge connects your existing smart meter to solar inverters that communicate over Modbus.

It reads your home's power usage through the P1 port and converts it into Modbus data. Your inverter sees it as a compatible energy meter and can use the readings to control its output.

This makes features like **zero export and sub-zero export** possible without buying a separate energy meter.

## Why OpenP1Bridge?

Most homes already have a smart meter installed. So why buy another meter just to give your inverter the same information?

OpenP1Bridge reuses the meter you already have. It acts as a bridge between your P1 meter and your inverter, translating the readings into the format the inverter expects.

- Reuse your existing smart meter.
- No separate Modbus energy meter needed.
- Enable zero-export and export-limiting features.
- Keep everything local, without cloud services.

## How it works

1. Your smart meter measures electricity usage and grid export.
2. OpenP1Bridge reads the data through the P1 port.
3. The ESP32 converts the readings into Modbus data.
4. Your inverter reads the data as if it came from a supported energy meter.
5. The inverter adjusts its output based on your actual grid usage.

## Device support

The goal is to support as many meters and inverters as possible.

Currently, the project focuses on Dutch P1 smart meters and Modbus-compatible solar inverters. Support for other metering devices and inverters can be added over time.

Have an inverter or meter that isn't supported yet? Contributions are welcome! Feel free to open an issue or submit a pull request.

## Additional integrations

OpenP1Bridge can also share meter readings with:

- Home Assistant
- HomeWizard
- MQTT
- ESPHome

## Documentation

- [Firmware, building and flashing](firmware/README.md)
- [Web interface](webapp/)
- [PCB and enclosure design](pcbdesign/README.md)

## Releases

Tagged releases include the firmware images, PCB manufacturing files (Gerbers,
drill files, BOM and positions), KiCad and SolidCraft STEP models, printable
enclosure models, and the hardware source archive. See
[pcbdesign/README.md](pcbdesign/README.md) for the asset list.
