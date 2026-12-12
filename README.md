# Ultrasonic Proximity Detection Using STM32

An embedded proximity-monitoring and safety-control prototype built around the **STM32 NUCLEO-F446RE**. An HC-SR04 ultrasonic sensor measures distance; an SSD1306 OLED displays the reading and system status, while LEDs and a buzzer provide state indications.

This project was developed to practise STM32 peripheral configuration, timer input capture, interrupts, GPIO control, and embedded state-machine design.

## Project demo

![Project hardware setup](project-setup.jpg)

[Watch the project demonstration](project-demo.mp4)

## Hardware used

- STM32 NUCLEO-F446RE
- HC-SR04 ultrasonic distance sensor
- SSD1306 128×64 I²C OLED
- Green, yellow and red LEDs with current-limiting resistors
- Resistor divider for the HC-SR04 ECHO signal
- Breadboard and jumper wires
- Active buzzer connected to the configured GPIO output

The HC-SR04 ECHO signal is 5 V and must be reduced to a safe level before connecting it to the STM32 input. Check the OLED module's supply and I²C pull-up voltage requirements for the specific module being used.

## How it works

The STM32 periodically triggers the ultrasonic sensor and measures the ECHO pulse using timer input capture. The calculated distance is displayed on the OLED and passed to the safety-state logic.

| State | Indication |
| --- | --- |
| SAFE | Green LED; buzzer off |
| WARNING | Yellow LED; slow buzzer beeping |
| CRITICAL | Red LED; fast buzzer beeping |
| NO ECHO | No valid distance is displayed; safety output is disabled |
| EMERGENCY STOP | Latched stop state; continuous buzzer until successful manual re-arm |

The firmware filters distance readings and uses hysteresis when returning to safer states to reduce rapid state changes. Missing or invalid sensor readings prevent the motion-enable output from being asserted. The onboard B1 button provides the emergency-stop and manual re-arm interaction.

**PB10 is a logic-level motion-enable output for bench testing; no motor is connected.** This prototype is for learning and demonstration, not a certified machine-safety controller.

## Firmware

The firmware is written in C using STM32 HAL and CMSIS. It uses:

- TIM3 for the ultrasonic trigger
- TIM2 input capture for measuring the ECHO pulse
- I²C for OLED communication
- GPIO and EXTI for status outputs and the onboard button
- Independent watchdog for basic fault recovery

## Build and flash

1. Install STM32CubeIDE.
2. Import the project from the `Firmware` directory using **File → Import → Existing Projects into Workspace**.
3. Select the `STM32_Robotic_Safety` project.
4. Build using the Debug or Release configuration.
5. Connect the NUCLEO board through its ST-LINK USB connector and flash/debug from STM32CubeIDE.

The supplied HEX image is available at `Firmware/STM32_Robotic_Safety.hex` and can be programmed using STM32CubeProgrammer.

The STM32CubeMX configuration is included as an `.ioc` file.

## Tests

Unit tests for the controller logic are in `Tests/unit`. See `Tests/unit/run.ps1` for the test runner.

## Limitations

Ultrasonic readings depend on the target's shape, angle, material and surrounding conditions. The sensor may miss soft, narrow or angled objects and has a near-range blind zone. Test the setup on a bench; do not use it as the only safety mechanism in real machinery.

## License

Project code is released under the MIT License. STM32 HAL and CMSIS components retain their original upstream licenses and copyright notices.
