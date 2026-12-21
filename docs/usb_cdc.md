# USB CDC Bring-up and Validation

## 1. Overview

The STM32F401 motor controller communicates with a Linux host over USB CDC. The Linux host will eventually send motor duty commands to the STM32 and receive status and fault information.

USB was developed and verified independently of the motor-control protocol. The first objective was to establish reliable basic communication before introducing command parsing, motor actuation, or ROS2 integration.

Development was carried out in two stages:

1. Bring up USB CDC using a working STM32CubeIDE and TinyUSB example to validate the hardware and establish a reference implementation.
2. Port the example into the project's CMake-based bare-metal firmware using CMSIS, existing peripheral drivers, and TinyUSB.

Both implementations successfully enumerated on Linux in the echo test.

This document records the design, integration process, debugging observations, and remaining verification work.

## 2. USB communication model

### 2.1 Host and device roles

USB uses an asymmetric architecture. The host manages the bus, initiates transfers, and enumerates connected devices.

In this project:

- **Linux / Jetson Nano:** USB host.
- **STM32F401:** USB device.

The STM32 operates in fixed device mode. USB OTG role switching is not required.

### 2.2 Why USB CDC?

USB is chosen because it will already power the STM32 and can serve already as the communication channel for motor commands and status. I also wanted to avoid many wires hanging from Jetson Nano to the STM32. The USB cable is already required for power, so it is convenient to use the same cable for communication.

USB Communication Device Class (CDC), using the Abstract Control Model (ACM), provides a serial-style interface over USB.

Linux can expose a CDC-ACM device as `/dev/ttyACM*`, allowing communication through standard serial applications and libraries.

CDC was selected because it offers a straightforward interface for the planned binary motor-control protocol and has also multiple examples online and is easy to integrate. I found it the most suitable unlike HID or MSC classes.

TinyUSB is chosen for the same reason of not depending on HAL and having a simple interface. It is also well documented and has multiple examples for STM32F4 series.

USB CDC exposes a stream of application bytes. It does not preserve application-defined message boundaries. A complete command may arrive across multiple reads, and multiple commands may arrive together. Framing, validation, and recovery from incomplete messages must therefore be handled by the application protocol.

### 2.3 USB endpoints and transfers

Endpoint directions are defined from the host's perspective:

- **IN:** Device to host.
- **OUT:** Host to device.

A typical CDC-ACM implementation uses a control endpoint for USB enumeration and standard requests, bulk endpoints for application data, and an interrupt IN endpoint for CDC notifications.

TinyUSB handles USB transactions, endpoint management, control requests, and transfers. The application interacts with its CDC interface (init/read/write functions).

## 3. STM32 USB hardware configuration

### 3.1 Hardware and pin allocation

The STM32F401 provides a USB OTG Full Speed peripheral with an embedded FS PHY.

| Parameter | Configuration |
|---|---|
| MCU | STM32F401RCT6 |
| Peripheral | USB OTG FS |
| Role | Device |
| Speed | Full Speed, 12 Mbit/s |
| USB D− | PA11, AF10 |
| USB D+ | PA12, AF10 |
| VBUS sensing | Disabled as the pin is needed for a motor direction signal |
| OTG ID | Not used (no role switching) |

PA8, PA9, and PA10 require special consideration because of their alternate USB functions and the existing motor-control wiring.

PA8 can provide USB SOF output, but external SOF output is not required. The pin remains available for `TIM1_CH1` PWM.

PA9 supports USB VBUS sensing but is allocated to a motor direction signal. Hardware VBUS sensing must therefore remain disabled in the USB configuration.

PA10 supports the USB OTG ID function, which is not required for fixed device-only operation. It remains allocated to the motor interface.

The application configures PA11 and PA12 as alternate-function using AF10.

There might be a problem with disabling VBUS sensing. This pin allows the USB driver to detect when the host power is available and the device is connected. Without it maybe detecting disconnection is not possible. There is a bit in `OTG_FS_GCCFG` for host-side VBUS sensing. This will be investigated later.

Note: VBUS

### 3.2 Clock configuration

USB FS requires an accurate nominal 48 MHz clock. The selected STM32 clock configuration derives this clock from the main PLL's Q output.

The intended configuration uses a 25 MHz HSE source. Refer to [clock_verification.md](clock_verification.md) for the complete clock configuration and calculations.

The firmware verifies that the PLL is selected, HSE is its source, and the PLLM, PLLN, and PLLQ values yield the intended USB clock.

The distinction between an external crystal and an externally supplied clock is also important. The RCC `HSEBYP` setting determines whether the oscillator circuit is bypassed. If this register is 1 then the HSE is assumed to be an externally supplied clock. If it is 0 then the HSE is assumed to be a crystal oscillator.

An Observation: if both `HSEON` and `HSEBYP` are 1 then the internal oscilator is bypassed and the external clock is used. If we try to toggle the `HSEBYP` bit to 0 while HSE is enabled, it will not work. We must first disable `HSE`, then change the bypass bit, then enable `HSE` again.

### 3.3 Peripheral initialization

The STM32-specific USB initialization prepares the hardware before starting TinyUSB.

The responsibilities are:

1. Verify the system and USB clock configuration.
2. Enable the USB OTG FS peripheral clock through RCC.
3. Configure PA11 and PA12 for USB.
4. Configure TinyUSB's DWC2 driver for device operation without hardware VBUS sensing.
5. Initialize TinyUSB.
6. Configure and enable the USB interrupt in the NVIC.

The USB IRQ handler forwards control to TinyUSB:

```c
void OTG_FS_IRQHandler(void)
{
    tusb_int_handler(0, true);
}
```

The application regularly calls `tud_task()` in its main loop so TinyUSB can process deferred USB events and CDC requests.

USB interrupt priority is expressed using CMSIS's logical NVIC priority values. The STM32F401 implements four priority bits, so the valid logical priorities are 0–15.

## 4. TinyUSB integration

### 4.1 Division of responsibilities

The firmware uses bare-metal CMSIS and custom peripheral drivers for board-level configuration. TinyUSB provides the USB protocol stack and the DWC2 device controller driver.

The responsibility boundary is:

```text
Application
  CDC data handling
  Future binary motor-command protocol
        |
TinyUSB CDC class driver
        |
TinyUSB USB device stack
  Descriptors, enumeration, control requests
        |
TinyUSB DWC2 device controller driver
  USB peripheral registers, FIFOs, endpoints
        |
STM32 USB OTG FS hardware
```

The custom board initialization provides the necessary clocks, pins, and interrupt connection. It does not independently initialize USB endpoints or control transfers.

This distinction was important during migration from CubeIDE. The CubeIDE example contained HAL PCD configuration fields for endpoint count, PHY selection, speed, DMA, SOF, low-power operation, and VBUS sensing. These were not part of the final implementation because TinyUSB's DWC2 driver handles these configurations.

The final implementation uses TinyUSB as the owner of the USB controller rather than combining the HAL PCD driver with TinyUSB.

### 4.2 Configuration files and APIs

| Component | Purpose |
|---|---|
| `tusb_config.h` | Compile-time USB stack and class configuration |
| `board_api.h` | Helper functions for board-specific operations like getting the board ID |
| `usb_descriptors.c` | USB device, configuration, interface, and string descriptors |
| `usb.c` | STM32-specific USB initialization and interrupt forwarding |
| `tud_configure()` | Optional controller-specific configuration before initialization (for example, VBUS sensing) |
| `tusb_init()` | Initialize the selected USB root-hub port and stack |
| `tusb_int_handler()` | Forward hardware interrupts to TinyUSB |
| `tud_task()` | Process pending USB device events |
| `tud_cdc_read()` | Read received CDC bytes |
| `tud_cdc_write()` | Queue CDC bytes for transmission |
| `tud_cdc_write_flush()` | Flush queued CDC transmit data |

### 4.3 CMake integration

TinyUSB is compiled as a separate static library, `libtinyusb.a`, and linked into the firmware executable.

The library includes the general TinyUSB device stack, the enabled CDC class implementation, and the STM32-compatible DWC2 controller sources.

The DWC2 sources were not automatically included by the initial general TinyUSB source selection.

Because TinyUSB is a separate CMake target, its compile options, MCU definitions, and include directories must be configured independently. In particular, the TinyUSB target must use an ARM ABI compatible with the main firmware:

```text
-mcpu=cortex-m4
-mfpu=fpv4-sp-d16
-mfloat-abi=hard
-mthumb
```

The library also requires the appropriate STM32 device (`STM32F401xC` needed to be a compile definition to determine the correct device and CMSIS Core headers). Also for example, a missing `system_stm32f4xx.h` file caused compilations errors because it defines the `extern` variable `SystemCoreClock` needed in the USB driver.

## 5. USB device identity and descriptors

USB enumeration begins when the host detects the connected device and requests descriptors.

Descriptors tell Linux what the device is, which interfaces it provides, and which endpoints are available.

For the CDC application, the declared interface count, endpoint layout, class configuration, and total descriptor length must remain consistent.

One earlier issue occurred because Mass Storage Class (MSC) descriptors remained in the copied example after MSC support had been disabled. This produced errors involving `MSC_SUBCLASS_SCSI` and `MSC_PROTOCOL_BOT`.

The CDC-only configuration was corrected by removing the unused MSC interfaces and updating the descriptor structure accordingly.

The TinyUSB example USB identity used during development included:

| VID:PID | Device |
|---|---|
| `0483:3748` | ST-LINK programmer |
| `0483:df11` | STM32 factory DFU bootloader |
| `cafe:4006` | TinyUSB test application |

The TinyUSB development identity should not be represented as a product-specific assigned VID/PID for the robot.

### 5.1 Device serial number

The STM32F401 has a factory-programmed 96-bit unique device identifier, accessible through memory-mapped addresses.

| Address | Data |
|---|---|
| `0x1FFF7A10` | UID bits 31–0 |
| `0x1FFF7A14` | UID bits 63–32 |
| `0x1FFF7A18` | UID bits 95–64 |

The UID can be used to generate a device-specific USB serial number.

This is useful because Linux device names such as `/dev/ttyACM0` are assigned dynamically. A persistent `/dev/serial/by-id/` path is preferable when the Jetson must identify the motor controller reliably.

Reading the UID also illustrates memory-mapped data access. Read-only hardware values can be accessed through appropriately typed `const volatile` pointers. Care is required with destination buffer length, alignment, and pointer casts, especially when converting 32-bit UID words into byte-oriented USB string descriptors.

Persistent device identification remains to be verified in the final firmware.

## 6. Debugging and integration history

### 6.1 HSE startup failure in CubeIDE

One of the most important failures occurred before USB enumeration.

The CubeIDE firmware was not reaching USB initialization because `HAL_RCC_OscConfig()` returned `HAL_TIMEOUT`.

The relevant RCC register snapshot was:

```text
RCC_CR = 0x00056B83
```

The observed register state was:

| Field | Observation |
|---|---|
| HSION | 1 |
| HSIRDY | 1 |
| HSEON | 1 |
| HSERDY | 0 |
| HSEBYP | 1 |
| PLLON | 0 |
| PLLRDY | 0 |

HSE was enabled in bypass mode but never became ready. Since HAL was waiting for HSE readiness, initialization did not reach the PLL or USB stack.

The debugging process used the register state to locate the failure at clock initialization rather than assuming a USB descriptor or cable problem.

The HSE configuration was corrected and enumeration subsequently succeeded. The precise reason `HSEBYP` initially remained set was not conclusively established.

This case demonstrated the value of identifying the first failing initialization step and checking the corresponding hardware state.

### 6.2 TinyUSB build and linker issues

The migration to the bare-metal project exposed several problems:

| Problem | Cause | Resolution |
|---|---|---|
| `bsp/board_api.h` not found | Descriptor source depended on TinyUSB's example BSP | Removed or replaced unnecessary example-specific dependency |
| `dcd_int_handler` undefined | Hardware-specific DWC2 driver not linked | Added DWC2 driver sources |
| VFP register argument mismatch | Firmware and TinyUSB compiled with incompatible floating-point ABIs | Applied matching CPU/ABI options to both CMake targets |
| `core_cm4.h` not found | TinyUSB target lacked CMSIS Core include path | Added the required include directory |
| `SystemCoreClock` undefined | CMSIS system variable had no linked definition | Added ST's `system_stm32f4xx.c` |
| `SystemCoreClock` multiply defined | An attempted definition was placed in a shared header | Removed duplicate definitions and retained one linked definition |

The `SystemCoreClock` issue was particularly useful for understanding C compilation and linking.

The CMSIS header declares the variable using `extern`, allowing source files to reference it. That declaration does not allocate storage. A definition must exist in exactly one linked translation unit.

Adding the CMSIS system source resolved the missing definition. The application's custom clock initialization must still ensure `SystemCoreClock` represents the actual HCLK after the clock configuration changes.

### 6.3 Additional CubeIDE debugging issues

Other problems encountered during the initial bring-up included:

- There was a mismatch between the [`board_api.h`](../3rd_party/tinyusb/hw/bsp/board_api.h) header from the example BSP and the youtube examples. The functions `board_get_unique_id()` and `board_get_serial_number()` were not correctly defined in the example BSP header. The solution was to add the missing declarations to the header.
- `UID_BASE` not being declared because the necessary STM32 device header was missing. Solution was to include `stm32f4xx.h` in [board_api.h](../firmware/bsp/include/board_api.h).

## 7. Hardware validation results

The following results have been confirmed during development.

| Test | Result | Evidence |
|---|---|---|
| CubeIDE CDC example compilation | Pass | Working test firmware |
| CubeIDE USB enumeration | Pass | Linux recognized USB device |
| CubeIDE CDC communication | Pass | ASCII data exchanged |
| Bare-metal CMake compilation and linking | Pass | Firmware build |
| Bare-metal USB enumeration | Pass | Linux recognized STM32 |
| Linux to STM32 reception | Pass | Data received by firmware |
| STM32 to Linux transmission | Pass | Data returned to host |

The initial CubeIDE bring-up established a working hardware and TinyUSB reference.

The bare-metal test then demonstrated that the custom firmware could initialize USB and exchange application data without relying on HAL PCD initialization.

## 8. Remaining validation

The next tests should be performed before USB communication is allowed to command the motors.

- **Binary data integrity:** Test arbitrary byte sequences, including `0x00`, `0xFF`, and bytes used as protocol framing markers.
- **Fragmented and combined reads:** Confirm the future parser handles incomplete and multiple frames independently of USB read boundaries.
- **Sustained communication:** Exercise repeated transfers and observe missing, reordered, or duplicated application bytes.
- **Transmit-buffer behavior:** Verify how the firmware handles a full CDC transmit buffer and partial writes.
- **Disconnect and reconnect:** Verify recovery after unplugging USB without resetting the STM32. There is a not implemented `usb_reset()` function in TinyUSB that can be called to reset the USB stack. This will be tested later.
- **Host restart and USB reset:** Confirm that communication can recover from ordinary host-side changes.
- **Timing and responsiveness:** Ensure USB task processing doesn't interfere with motor-safety timing.
- **Motor safety:** Confirm that losing communication forces motor outputs to a safe state within the agreed command timeout.

## 9. Next development milestone

Basic USB CDC bring-up is complete.

The next stage is the binary communication protocol between Linux and the STM32. The agreed protocol will use message framing, sequence numbers, and CRC-16.

The protocol implementation will be shared between the STM32 firmware and Linux and tested independently of motor hardware.
