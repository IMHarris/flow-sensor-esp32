# ESP32C3 Flow Sensor Firmware

Firmware for XAIO ESP32C3 module to monitor flow sensors for the [SIP (Smart Irrigation Program)](https://github.com/Dan-in-CA/SIP) irrigation controller.

## Overview

This firmware runs on the XAIO ESP32C3 mounted on the [SIP Pi HAT](https://github.com/IMHarris/SIP-Pi-hat) and monitors flow sensor pulses, communicating the data to the Raspberry Pi via UART.

## Features

- Flow sensor pulse monitoring
- UART communication with Raspberry Pi
- Compatible with SIP flow plugin

## Hardware

- XAIO ESP32C3 module
- Flow sensor input
- UART communication (115200 baud default)

See the [SIP Pi HAT hardware repository](https://github.com/IMHarris/SIP-Pi-hat) for complete schematic and PCB design.

## Development

This project uses PlatformIO for building and uploading.

### Requirements

- PlatformIO Core or IDE
- XAIO ESP32C3 board

### Building

```bash
pio run
```

### Uploading

```bash
pio run --target upload
```

## Related Projects

- [SIP Irrigation Controller](https://github.com/Dan-in-CA/SIP)
- [SIP Plugins](https://github.com/IMHarris/sip_plugins_iansfork)
- [SIP Pi HAT Hardware](https://github.com/IMHarris/SIP-Pi-hat)