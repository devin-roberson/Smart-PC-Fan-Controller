# Smart-PC-Fan-Controller
Final Project for CMPE-146

## Wiring and pins

This setup uses a TI MSP-EXP432P401R LaunchPad, a 12 V four-pin PWM fan, and a 10 kΩ NTC thermistor rated at 25 °C. Use a 10 kΩ fixed resistor for the thermistor divider and a 4.7 kΩ base resistor with an NPN transistor such as a 2N2222A. Check the transistor's datasheet for the emitter, base, and collector positions because the lead order varies by part and package.

### Power and shared ground

Wire the circuit with both supplies off. Power the LaunchPad over USB and the fan from a separate 12 V DC supply. Tie supply negative, LaunchPad GND, fan pin 1, the transistor emitter, and the grounded thermistor leg to the same breadboard ground rail. The 12 V positive lead goes only to fan pin 2.

### LaunchPad header pins

| LaunchPad pin | Header position | Connect to |
| --- | --- | --- |
| `3.3 V` | J1 pin 1 | The 10 kΩ fixed resistor in the thermistor divider |
| `GND` | J2 pin 20 | Shared ground rail |
| `P5.5 / A0` | J3 pin 30 | Junction of the fixed resistor and thermistor |
| `P6.7` | J4 pin 35 | Fan pin 3 (tachometer) |
| `P2.4` | J4 pin 38 | 4.7 kΩ resistor in series with the NPN base |

The firmware enables the internal 3.3 V pull-up on `P6.7`. If you add an external tach pull-up, connect it from the fan pin 3 / `P6.7` junction to **3.3 V**.

### Fan connector and PWM driver

Look into the four holes of the fan motor plug with the wires pointing away from you. Rotate the plug until the hole outside the keyed three-pin section is on the right. That extra hole is **pin 4**, and **pin 1** is on the far left. Use the guide rails to identify the pins when the wires are all the same color.

| Fan pin | Signal | Connect to |
| --- | --- | --- |
| 1 | Ground | Shared ground rail |
| 2 | Motor power | External supply positive (+12 V) |
| 3 | Tachometer | LaunchPad `P6.7` |
| 4 | PWM | NPN collector |

Connect the **NPN emitter** to shared ground. Connect the **NPN base** to `P2.4` through the **4.7 kΩ resistor**. Leave any separate fan lighting connector unplugged.

### Thermistor divider

```text
LaunchPad 3.3 V -- 10 kΩ fixed resistor --+-- 10 kΩ NTC thermistor -- shared GND
                                        |
                                        +-- P5.5 / A0 (J3 pin 30)
```

On a breadboard, put one leg of each part in the same connected row and run a jumper from that row to `P5.5`. The remaining fixed resistor leg goes to 3.3 V, and the remaining thermistor leg goes to ground.

### OLED and S1 button

Use a 3.3 V-compatible 128×64 SSD1306 I²C breakout, such as Adafruit #326. This wiring uses the breakout's I²C pull-ups.

| OLED pin | LaunchPad pin |
| --- | --- |
| VIN | 3.3 V (J1 pin 1) |
| GND | Shared ground |
| SDA | `P6.4` (J1 pin 10) |
| SCL | `P6.5` (J1 pin 9) |

Build with `-FreeRTOS` for the display and button. Onboard **S1** (`P1.1`) toggles between **Status** (temperature, PWM, and RPM) and **Fan Curve** (30 °C at 30% and 35 °C at 100%). S1 uses the internal pull-up and needs no external wiring. The display driver tries I²C addresses `0x3D` and `0x3C`.

### Onboard connections

The USB console uses the LaunchPad's built-in XDS110 serial connection on `P1.2` (RX) and `P1.3` (TX) through the LaunchPad's factory connections. The FreeRTOS heartbeat blinks the built-in red LED on `P1.0`.

## Firmware layout and rubric

| Part | What it does | Rubric requirement |
| --- | --- | --- |
| `main.cpp` | Initializes the LaunchPad and starts the selected build. | **Code organization (5 points)**. Separates the entry point from the application, drivers, and tasks. |
| `rtos/Tasks.cpp` | `Temperature` samples every 200 ms and sends the latest reading to `FanControl` through a FreeRTOS queue. `FanControl` applies PWM and sends telemetry through a second queue to `Display`. A FreeRTOS software timer toggles the LaunchPad red LED every 500 ms for the heartbeat. | **Concurrency (10 points)**. Three meaningful tasks, two FreeRTOS queues, and the required heartbeat. Build with `-FreeRTOS` for the graded demo. |
| `app/FanController.cpp` | Translates thermistor readings into fan PWM and reports measured RPM. Commands full speed during startup and on a sensor fault. | **External input and output (15 points)**. The external thermistor changes the speed of the external fan in real time. |
| `app/Display.cpp` | Debounces onboard S1 and toggles the OLED between Status and Fan Curve. | **External input and output (15 points)**. The OLED makes the thermistor response visible on the Status screen. S1 is an onboard UI control. The thermistor fulfills the external input requirement. |
| `drivers/` | Implements the thermistor, four-wire fan, and SSD1306 drivers through the class ADC, PWM, GPIO interrupt, and I²C interfaces. | **Portable drivers (10 points)**. The rubric requires at least two drivers without MCU register access, including at least one for an external device. |
| `platform/LaunchPad.cpp` | Owns MSP432 registers, pin configuration, interrupts, and the USB serial connection. | **Portable drivers (10 points)** and **code organization (5 points)**. Keeps hardware-specific code in the board adapter. |

### Demo and presentation evidence

- **Standalone boot (5 points)** and **live demo (25 points)** are demonstrated on hardware. Cold-boot the FreeRTOS build without a debugger session and run the five-minute demo. Warm the thermistor to show the fan speed changing. Press S1 to switch screens and show that the built-in red LED blinks without button presses.
- **Presentation report.** Use the exact task names above on the task slide. Show both queues on the communication slide and the portable drivers on the driver slide. The wiring tables can inform the wiring diagram and parts list.
- **Logic-analyzer capture (4 slide points).** Capture and explain an OLED I²C update or the PWM and tach signals between the LaunchPad and the fan.

## Build

Run from the repo in Windows PowerShell. The first command builds the polling firmware. The second builds the FreeRTOS starter.

```powershell
powershell.exe -ExecutionPolicy RemoteSigned -File .\Build-Firmware.ps1
powershell.exe -ExecutionPolicy RemoteSigned -File .\Build-Firmware.ps1 -FreeRTOS
```

The script prints the output ELF path. It uses Arm GNU Toolchain, the TI SimpleLink MSP432P4 SDK, and the CMPE 146 MSP-EXP432P401R course checkout. Override the local defaults with `-ToolchainBin`, `-SdkRoot`, and `-CourseRoot` on another machine.

After flashing either build, use `Monitor-Fan.ps1` on the XDS110 application UART at 9600 baud. The default port is COM3. The current PWM curve goes from 30% at 30 °C to 100% at 35 °C.
