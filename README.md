# STM32–Jetson HW Interface

A motor-control interface for a four-wheel mobile robot, built around an STM32F401 microcontroller and a Jetson Nano running ROS 2.

The project separates high-level robot control from low-level motor actuation. The Jetson is responsible for robot kinematics and ROS control, while the STM32 handles motor PWM, direction control, command validation, and safety.

The firmware is being developed using bare-metal CMSIS and custom peripheral drivers. TinyUSB provides USB CDC communication.

## Hardware

- **Microcontroller:** STM32F401RCT6 Black Pill
- **Motor drivers:** 2 × L298N
- **Motors:** 4 × brushed DC motors, without encoders
- **Host:** Jetson Nano

## Architecture

```text
                  Jetson Nano
              ROS 2 Humble / Nav2
                       |
                       v
                   controller
                       |
                       v
             ros2_control SystemInterface
                       |
                       v
              USB CDC binary protocol
                       |
                       v
                   STM32F401
                       |
           +-----------+-----------+
           |                       |
     Command validation       Safety handling
           |                       |
           +-----------+-----------+
                       |
                       v
               Motor duty control
                       |
                       v
                PWM + Direction
                       |
                       v
                 2 x L298N
                       |
                       v
                   4 Motors
```

The STM32 receives four signed duty values. Robot kinematics stay on the Jetson so the interface can support a different drive configuration later without redesigning the firmware protocol.

## Firmware architecture

The project follows a layered structure:

```text
app
 |
services
 |
devices
 |
bsp
 |
drivers
 |
STM32 hardware
```

- **Drivers:** Reusable clock, GPIO, PWM, and peripheral support.
- **BSP:** Board configuration and physical pin assignments.
- **Devices:** Individual motor abstraction.
- **Services:** Communication, command processing, motor coordination, and safety.
- **Application:** Initialization and main-loop scheduling.

## Current development status

| Component | Status |
|---|---|
| GPIO driver | Implemented and tested |
| Clock driver | Implemented and tested |
| PWM driver | Implemented and tested |
| Four-motor control | Hardware integration tested |
| Bare-metal TinyUSB integration | Implemented |
| Linux USB enumeration | Verified |
| USB CDC receive/transmit | Verified |
| Binary command protocol | Pending |
| Motor command timeout | Pending |
| Independent watchdog | Pending |
| ROS 2 hardware interface | Pending |
| Nav2 integration | Pending |

## Development tools

- Linux
- VS Code
- CMake and Ninja
- ARM GNU Toolchain (`arm-none-eabi-gcc`)
- CMSIS
- TinyUSB
- ST-LINK / STM32CubeProgrammer
- Git
- Unity and CTest for host-side testing

## Building the firmware

From the repository root:

```bash
cmake -S firmware -B firmware/build/Debug \
  -DCMAKE_BUILD_TYPE=Debug

cmake --build firmware/build/Debug
```

<!-- ## USB communication test

With the motors disconnected from power, flash the USB CDC test firmware and connect the STM32 to a Linux host.

Check enumeration:

```bash
lsusb
```

Monitor kernel events:

```bash
sudo dmesg -w
```

Find CDC devices:

```bash
ls /dev/ttyACM*
```

A serial terminal or a small PySerial test program can then be used to exchange data.

The basic receive/transmit test has been completed. Binary payload integrity, extended transfers, and unplug/replug behavior remain to be tested.

## Communication protocol

The agreed protocol uses binary frames containing:

- Frame synchronization.
- Message length and type.
- Sequence numbers.
- Four signed motor-duty commands.
- CRC-16/CCITT-FALSE for error detection.

Duty commands range from −1000 to +1000 per mille.

The protocol code is intended to be shared between STM32 firmware and Linux and tested independently of hardware.

The STM32 will reject malformed or out-of-range commands. -->

## Safety design

The intended safeguards are:

- Motor outputs disabled during startup.
- Hardware pull-downs on enable inputs.
- Command validation before actuation.
- A 200 ms timeout after the last valid motor command.
- Duty ramping.
- Safe handling of motor direction reversal.
- Independent watchdog.
- Fault handling and status reporting.
- Physical motor-power cutoff.

These are design requirements and have not yet been fully implemented or validated.

## Testing

The project uses host-side unit tests for logic that does not require MCU registers and hardware tests for peripheral and motor behavior.

Completed testing includes clock configuration checks, PWM register behavior, individual motors, four-motor sequences, and USB CDC communication.

Outstanding tests include protocol framing and CRC validation, malformed-frame recovery, USB robustness, command timeouts, watchdog behavior, and integrated safety tests.

## Documentation

- [Hardware wiring](docs/wiring.md)
- [Clock setup](docs/clock_verification.md)
- [USB CDC bring-up](docs/usb_cdc.md)
- [Motor-interface architecture](docs/architecture.md)
- [Communication protocol](docs/comm_protocol.md)
- [Jenkins CI notes](docs/jenkins-ci-notes.md)

## Roadmap

The next stage is to implement the shared binary protocol and test communication between Linux and the STM32 without ROS or powered motors.

After protocol and safety validation, the Jetson-side `ros2_control` hardware interface will connect the controller to ROS 2 and Nav2.

## Project objective

The goal is a safe, maintainable, testable motor interface that connects a real four-wheel robot to the ROS 2 control stack.

The project also serves as a practical study and refresher of STM32 peripherals, embedded C, USB communication, firmware architecture, and hardware/software integration.