# Breadboard hole map

Use the labeled nets in the editable [breadboard view](breadboard.svg). Below is one placement for two standard solderless breadboards with rows numbered and columns A–J. Within a row, A–E are one strip and F–J are a separate strip. Test both rails for continuity before using them.

**Board A, sensor and display**

| Hole or rail | Connection |
|---|---|
| Red rail | Nucleo 5V, sensor only |
| Blue rail | Nucleo GND and Board B ground |
| A3, A4, A5, A6 | Jumpers from HC-SR04 VCC, TRIG, ECHO, GND respectively |
| E3, E4, E6 | Jump to red rail, Nucleo D4 and blue rail respectively |
| B5–B9 | R1, 2.2 kΩ |
| C9–C10 | R2, 3.3 kΩ |
| E9 | Divider E to A0 after pre-power checks |
| E10 | Jump to blue rail |
| F3, F4, F5, F6 | Wires from the verified OLED VCC, SCL, SDA and GND respectively, according to the module's marked order |
| J3, J4, J5, J6 | Jump to Nucleo 3V3, D15, D14 and blue rail respectively |

**Board B, three LED channels**

| Color | MCU jumper to | Series resistor | LED anode, cathode | GND jumper |
|---|---|---|---|---|
| Green | D9 to A3 | C3–C4 | E4, F4 | J4 to blue rail |
| Yellow | D12 to A7 | C7–C8 | E8, F8 | J8 to blue rail |
| Red | D11 to A11 | C11–C12 | E12, F12 | J12 to blue rail |

For optional PB10 pull-down, put D6 on A14 and 10 kΩ between C14 and C15, then jump E15 to the blue rail. Trim or bend resistor leads only as needed to avoid touching adjacent strips.
