# STM32 Robotic Safety Controller

An STM32-based proximity monitoring and safety-control prototype built around the **NUCLEO-F446RE**. It uses an HC-SR04 ultrasonic sensor to measure distance, displays the reading and system state on an SSD1306 OLED, and indicates proximity through LEDs and a buzzer output.

The project was developed as an embedded systems learning project, with a focus on STM32 peripherals, timer input capture, interrupts, and safe state handling.

## Project demo

![Hardware setup](project-setup.jpg)

[Watch the project demo](project-demo.mp4)

## Hardware

- STM32 NUCLEO-F446RE
- HC-SR04 ultrasonic distance sensor
- SSD1306 128×64 I²C OLED
- Green, yellow and red LEDs with 330 Ω resistors
- 2.2 kΩ and 3.3 kΩ resistors for the sensor ECHO voltage divider
- Breadboard and jumper wires
- Optional active buzzer with a suitable driver

The HC-SR04 ECHO output is 5 V, so it must pass through the resistor divider before reaching the STM32 input. Check the OLED module's supply rating and I²C pull-up voltage before wiring it.

## How it works

The STM32 triggers the ultrasonic sensor periodically and measures the ECHO pulse using timer input capture. The measured distance is shown on the OLED and used to select the system state.

| State | Distance condition | Indication |
| --- | --- | --- |
| SAFE | Above 40 cm | Green LED |
| WARNING | Above 15 cm and up to 40 cm | Yellow LED and intermittent buzzer output |
| CRITICAL | 15 cm or less | Red LED and faster buzzer output |
| NO ECHO | Missing or invalid sensor reading | Flashing red LED |
| EMERGENCY STOP | Stop button latched | Red LED and buzzer output |

The firmware uses filtering and separate thresholds when returning to safer states to reduce rapid switching around the boundaries. A sensor fault disables the motion-enable output. The onboard B1 button provides a latched emergency stop and a deliberate re-arm sequence.

**PB10 is only a logic-level motion-enable output for bench testing. No motor is connected.** This prototype is for learning and demonstration, not a certified machine-safety controller.

## Firmware

The firmware is written in C using STM32 HAL and CMSIS. It uses:

- TIM3 to generate the ultrasonic trigger pulse
- TIM2 input capture to measure the ECHO pulse
- I²C to communicate with the OLED
- GPIO and EXTI for status outputs and the onboard button
- Independent watchdog for basic fault recovery

## Build and flash

1. Install STM32CubeIDE and open the project from the `Firmware` directory using **File → Import → Existing Projects into Workspace**.
2. Select the `STM32_Robotic_Safety` project.
3. Build using the Debug or Release configuration.
4. Connect the NUCLEO board through its ST-LINK USB connector and flash/debug from STM32CubeIDE.

The supplied HEX file is also available at `Firmware/STM32_Robotic_Safety.hex` for programming with STM32CubeProgrammer.

STM32CubeMX and the STM32CubeF4 package are useful if you want to regenerate the project from the included `.ioc` configuration.

## Hardware references

- [Circuit schematic](Hardware/schematic.svg)
- [Breadboard layout](Hardware/breadboard.svg)
- [Breadboard wiring notes](Hardware/breadboard.md)

## Tests

Basic unit tests for the controller logic are in the `Tests/unit` directory. See `Tests/unit/run.ps1` for the test runner.

## Limitations

Ultrasonic readings depend on the target's shape, angle, material and surrounding conditions. The sensor can miss soft, narrow or angled objects and has a near-range blind zone. Test the setup on a bench and do not use it as the only safety mechanism in real machinery.

## License

Project code is released under the MIT License. STM32 HAL and CMSIS components retain their original upstream licenses and copyright notices.
