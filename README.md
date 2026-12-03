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

Onboard **S1** (`P1.1`) toggles between **Status** (temperature, PWM, and RPM) and **Fan Curve** (30 °C at 30% and 35 °C at 100%). S1 uses the internal pull-up and needs no external wiring. The display driver tries I²C addresses `0x3D` and `0x3C`.

### Onboard connections

The USB console uses the LaunchPad's built-in XDS110 serial connection on `P1.2` (RX) and `P1.3` (TX) through the LaunchPad's factory connections. The FreeRTOS heartbeat blinks the built-in red LED on `P1.0`.

## Firmware layout and rubric

| Part | What it does | Rubric requirement |
| --- | --- | --- |
| `main.cpp` | Constructs every driver with its pins and starts the tasks. | **Code organization (5 points)**. Separates the entry point from the application, drivers, and tasks. |
| `rtos/Tasks.cpp` | `Temperature` samples every 200 ms and sends the latest reading to `FanControl` through a FreeRTOS queue. `FanControl` applies PWM and sends telemetry through a second queue to `Display`. A FreeRTOS software timer toggles the LaunchPad red LED every 500 ms for the heartbeat. | **Concurrency (10 points)**. Three meaningful tasks, two FreeRTOS queues, and the required heartbeat. |
| `app/FanController.cpp` | Translates thermistor readings into fan PWM, reports measured RPM over the serial console, and commands full speed during startup and on a sensor fault. | **External input and output (15 points)**. The external thermistor changes the speed of the external fan in real time. |
| `app/Display.cpp` | Debounces onboard S1 and toggles the OLED between Status and Fan Curve. | **External input and output (15 points)**. The OLED makes the thermistor response visible on the Status screen. S1 is an onboard UI control. The thermistor fulfills the external input requirement. |
| `drivers/` | Thermistor (`lab5::adc16_stream`), four-wire fan (`lab2::pwm` + `lab1::edge_triggered_interrupt`), SSD1306 OLED (`lab4::i2c`), and `InvertedPwm` for the NPN stage. No register access. | **Portable drivers (10 points)**. At least two drivers without MCU register access, including at least one for an external device. |
| `platform/` | The MSP432 drivers from the labs, implementing the `../hal` interfaces. See the table below. | **Code organization (5 points)**. Keeps all register and DriverLib access out of the portable drivers. |
| `rtos/FreeRTOSHooks.cpp`, `platform/runtime.cpp` | Hooks the shared `freertos_kernel` library needs, and the C++ runtime stubs the newlib-only link needs (as in Lab 5). | — |

### Lab drivers used

| File | From | Used for |
| --- | --- | --- |
| `platform/msp432_timer_a_pwm.cpp` | Lab 2 Timer_A PWM, generalized from TA2 to any timer/channel/pin | 25 kHz fan PWM on TA0.1 / `P2.4` |
| `platform/msp432_gpio.cpp` `output_pin` | Lab 3 register-level `gpio_output` | Heartbeat LED on `P1.0` |
| `platform/msp432_gpio.cpp` `input_pin` | Lab 5 `msp432_input_pin` | S1 on `P1.1` |
| `platform/msp432_gpio.cpp` `edge_interrupt` | New, `lab1::edge_triggered_interrupt` | Fan tach on `P6.7` |
| `platform/msp432_i2c.cpp` | Lab 4 `msp432_i2c`, generalized to eUSCI_B0-B2, with a programmed bit rate and bounded waits | OLED on eUSCI_B1 (`P6.4`/`P6.5`), 400 kHz |
| `platform/msp432_adc.cpp` | Lab 5 ADC14 + DMA driver, generalized to any input and the AVCC reference | Thermistor on `P5.5` / A0 |
| `platform/msp432_serial.cpp` | Lab 5 `msp432_serial_driver`, generalized to eUSCI_A0 and A2 | Console on the XDS110 USB COM port at 9600 baud |

### Demo and presentation evidence

- **Standalone boot (5 points)** and **live demo (25 points)** are demonstrated on hardware. Cold-boot the FreeRTOS build without a debugger session and run the five-minute demo. Warm the thermistor to show the fan speed changing. Press S1 to switch screens and show that the built-in red LED blinks without button presses.
- **Presentation report.** Use the exact task names above on the task slide. Show both queues on the communication slide and the portable drivers on the driver slide. The wiring tables can inform the wiring diagram and parts list.
- **Logic-analyzer capture (4 slide points).** Capture and explain an OLED I²C update or the PWM and tach signals between the LaunchPad and the fan.

## Build and flash

This folder is a Code Composer Studio project, like the labs. It references the shared `../freertos_kernel` project and the `../hal` interfaces, so keep it inside the course repo folder.

### In CCS

1. Open `cmpe146_msp_exp432p401r.theia-workspace` from the course repo. `Smart-PC-Fan-Controller` appears next to the labs. If it does not, use **File > Import Projects** and select this folder.
2. Build the project. CCS builds `freertos_kernel` first if needed.
3. Click **Debug** to flash over the XDS110, then run. For the standalone demo, stop debugging and press the LaunchPad reset button or power-cycle the board.

### From the command line

```powershell
powershell.exe -ExecutionPolicy RemoteSigned -File .\Build-Firmware.ps1          # build only
powershell.exe -ExecutionPolicy RemoteSigned -File .\Build-Firmware.ps1 -Flash   # build and flash
```

The script runs CCS's headless builder on this project's `.cproject` settings and writes `Debug/Smart-PC-Fan-Controller.out`. With `-Flash` it programs the board with DSLite using `targetConfigs/MSP432P401R.ccxml`. Close any CCS debug session first, because only one program can hold the XDS110. Override `-CcsRoot` if CCS is not in `C:/ti/ccs2101/ccs`.

After flashing, run `Monitor-Fan.ps1` to watch the XDS110 application UART at 9600 baud. The default port is COM3. The PWM curve goes from 30% at 30 °C to 100% at 35 °C.
