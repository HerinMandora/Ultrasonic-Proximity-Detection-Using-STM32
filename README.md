# STM32 Robotic Safety Controller

**Author and maintainer** · Herin Mandora

An educational proximity-safety prototype for the STM32 NUCLEO-F446RE. It reads an HC-SR04 ultrasonic sensor, shows the distance and state on an SSD1306 OLED, and drives three LEDs and a buzzer control output. The onboard B1 button provides a latched emergency stop. PB10 is a 3.3 V motion-enable signal for bench measurement. No motor is connected.

## Hardware and wiring

Use a NUCLEO-F446RE, HC-SR04, 128×64 SSD1306 I²C module, three LEDs, three 330 Ω LED resistors, 2.2 kΩ and 3.3 kΩ resistors for the ECHO divider, a breadboard, jumpers, and a USB data cable. A 10 kΩ pull-down and a verified active buzzer with a suitable driver are optional.

| Signal | STM32 pin | Nucleo connection | Wiring |
| --- | --- | --- | --- |
| Sensor supply | 5 V | CN7-18 | HC-SR04 VCC |
| Display supply | 3.3 V | CN7-16 | OLED VCC, after verifying the module rating |
| Ground | GND | CN7-20 or CN10-20 | Common return for the sensor, display, LEDs and buzzer driver |
| Ultrasonic trigger | PB5, TIM3_CH2 | D4 / CN10-29 | HC-SR04 TRIG |
| Ultrasonic echo | PA0, TIM2 TI1 | A0 / CN7-28 | Divider junction |
| OLED SCL | PB8, I²C1 SCL | D15 / CN10-3 | Module SCL |
| OLED SDA | PB9, I²C1 SDA | D14 / CN10-5 | Module SDA |
| Green LED | PC7 | D9 / CN10-19 | LED anode through 330 Ω |
| Yellow LED | PA6 | D12 / CN10-13 | LED anode through 330 Ω |
| Red LED | PA7 | D11 / CN10-15 | LED anode through 330 Ω |
| Motion enable | PB10 | D6 / CN10-25 | High-impedance probe only. Use 10 kΩ to GND for a defined low during reset |
| Buzzer control | PC5 | CN10-6 | Active-high 3.3 V logic input of a verified buzzer driver |
| Emergency stop | PC13, EXTI13 | Onboard blue B1 / CN7-23 | Active-low onboard button. No external wiring required |
| Programming and debug | PA13 SWDIO, PA14 SWCLK | Onboard ST-LINK / CN7-13 and CN7-15 | Use the ST-LINK USB connector and leave these pins unwired |

1. Disconnect USB before wiring. Join all grounds and use separate 5 V and 3.3 V rails. Connect each LED cathode to ground.
2. Wire HC-SR04 ECHO through **2.2 kΩ** to the divider junction and connect **3.3 kΩ** from the junction to ground. Before connecting ECHO and A0, temporarily apply a known 5 V to the top of the divider and measure about 3.0 V at the junction. Remove USB power and the test jumper before connecting ECHO and A0.
3. Check the OLED's pin order, 3.3 V supply rating and pull-up voltage before connecting it. The firmware tries I²C addresses `0x3C` and `0x3D`. If the module needs external I²C pull-ups, connect them to 3.3 V.
4. PC5 provides the alarm's on/off signal. Use a 3.3 V-compatible driver to switch a verified **active** buzzer from its rated supply. Ground the driver with the Nucleo and provide flyback protection for an inductive load. The buzzer's voltage and current requirements depend on the part. Leave it disconnected until those ratings and the driver are verified.

[Schematic](Hardware/schematic.svg) · [Breadboard diagram](Hardware/breadboard.svg) · [Breadboard hole map](Hardware/breadboard.md) · [ST UM1724 board pinout](https://www.st.com/resource/en/user_manual/dm00105823-stm32-nucleo64-boards-mb1136-stmicroelectronics.pdf#page=59)

## Firmware and safety behavior

TIM3 generates a 12 µs trigger every 70 ms. TIM2 captures both echo edges on TI1 at 1 µs resolution. The firmware converts the round-trip pulse width using 343 m/s for sound, accepts approximately 2–400 cm, and closes the echo window after 35 ms. The foreground loop evaluates safety, feeds the independent watchdog, and schedules interrupt-driven I²C display updates. The OLED shows the distance in centimeters and the current state.

| OLED state | Condition on approach | LED | PC5 buzzer |
| --- | --- | --- | --- |
| **SAFE** | Distance above 40 cm, subject to release hysteresis | Green steady | Off |
| **WARNING** | More than 15 cm and at most 40 cm | Yellow steady | 200 ms on every 1 s |
| **CRITICAL** | 15 cm or less | Red steady | 100 ms on every 200 ms |
| **NO ECHO** | Missing, invalid, or stale echo, or range still qualifying | Red flashes, 250 ms on and 250 ms off | Off |
| **EMERGENCY STOP** | B1 stop or independent watchdog reset | Red steady | Continuously on until rearmed |

The display uses a three-sample median. Once readings qualify, a close raw sample triggers a more restrictive state immediately. Both the raw and median distances must exceed 18 cm to leave CRITICAL and 43 cm to return to SAFE after a proximity alert. An invalid reading or 250 ms without a valid echo disarms PB10. After three consecutive valid echoes, the display automatically returns to the measured proximity state. An emergency-stop latch retains priority, and sensor recovery leaves PB10 disarmed.

PB10 goes high only while armed and SAFE. WARNING and CRITICAL lower PB10 without clearing the armed state. If the controller remains armed, returning to SAFE raises PB10 again. To arm after startup, a sensor fault, or an emergency stop, keep a steady target **beyond 43 cm** until the sensor has qualified. Press and hold **B1 for at least two seconds**, then release it. The release must remain stable for 40 ms. With PB10 armed, pressing B1 lowers it immediately and latches the stop. Release B1 and perform a separate deliberate hold and release with a clear target to rearm.

## Import, build and flash

The project is written in C with STM32 HAL and CMSIS. Use **STM32CubeIDE** with its Arm GNU toolchain to build and debug. **STM32CubeMX** and the STM32CubeF4 **1.28.3** package are needed for optional regeneration from the included `.ioc`. An ordinary IDE build uses the HAL, CMSIS, startup files and linker scripts already in the repository. [STM32CubeIDE workspace and project guide](https://dev.st.com/stm32cube-docs/stm32cubeide/2.3.0/en/docs/markup/QuickStart_Guide/QuickStart_Workspace.html)

1. Download and extract the repository ZIP. Open STM32CubeIDE and select **File → Import → General → Existing Projects into Workspace**.
2. Set **Select root directory** to the extracted `Firmware` folder. Select **STM32_Robotic_Safety**, leave **Copy projects into workspace** unchecked, and finish the import.
3. Right-click the project and use **Build Configurations → Set Active** to select **Debug** or **Release**. Select **Project → Build Project**. The build places its ELF in the corresponding configuration folder.
4. Connect the board through its onboard ST-LINK USB port. To program the build from the IDE, start an STM32 debug session with the selected ELF and onboard ST-LINK. Resume execution if the debugger stops at `main`.

### Flash the supplied HEX directly

Open STM32CubeProgrammer, select **ST-LINK**, and connect to the STM32F446RE. In **Erasing & Programming**, select the [release HEX](Firmware/STM32_Robotic_Safety.hex), enable **Verify programming**, and start programming. The Intel HEX includes the flash addresses. Run the program or press the board's black RESET button after verification. [STM32CubeProgrammer](https://www.st.com/content/st_com/en/stm32cubeprogrammer.html) · [Programming guide](https://dev.st.com/stm32cube-docs/prog/2.24.0/en/docs/markup/CubeProg_UserManual/Memory_programming_and_erasing.html)

## Bench checks and limitations

1. With PB10 connected only to a high-impedance probe, present a broad, flat target perpendicular to the transducer. At about 60 cm, expect SAFE and a steady green LED. Check that PB10 remains low until the B1 rearm gesture succeeds.
2. Move the target to about 30 cm and then 10 cm. Check WARNING with slow beeps, then CRITICAL with fast beeps. PB10 should be low in both states. Probe PC5 to check buzzer timing if the buzzer is disconnected.
3. Point the sensor into open space where no usable reflection returns. Expect NO ECHO, flashing red, a silent buzzer, and PB10 low. Restore the 60 cm target and confirm that the state recovers before rearming.
4. With PB10 high, press B1 and check that it goes low, red stays on and PC5 stays high. Release B1, then use a separate hold and release to rearm.

Ultrasonic readings vary with target shape, angle, material and air temperature. The sensor has a near blind zone and can miss thin, soft or angled targets. HC-SR04 clones can differ in how reliably they accept a 3.3 V trigger. Use this controller for bench learning only. Real machinery requires independent safety hardware and validation. [HC-SR04 data sheet](https://cdn.sparkfun.com/datasheets/Sensors/Proximity/HCSR04.pdf)

## License

Project-owned code is covered by the [MIT License](LICENSE). STM32 HAL and CMSIS retain their upstream copyright notices and licenses in `Firmware/Drivers`. The supplied HEX also includes code covered by the [newlib and libgloss notices](Firmware/Drivers/LICENSE.newlib).
