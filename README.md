# Introduction

pid-boost is a boost converter design that uses a PID control loop to regulate the output voltage. The current design uses the Teensy 4 MCU for the control loop. A more robust and efficient design might use FPGA for the control logic with better ADC selection, placement, and routing.

## Schematic

[![Schematic Preview](./schematic_preview.png)](./hardware/schematic.pdf)
*Click image to view full PDF schematic.*

# Setup

Clone this repository from GitHub:

```bash
git clone --recurse-submodules https://github.com/warnerjon12/pid-boost.git
cd pid-boost
```

Running 'Compile Project' in VS Code should do everything that is needed, or a terminal build can also be done:

```bash
cmake -G Ninja -B build
ninja -C build
```

This last step might fail with errors such as 'compiler not found'. In this case, run the CMake GUI:

```bash
cmake-gui ..
```

To compile for different boards, set 'TEENSY_BOARD' (e.g. `cmake -D TEENSY_BOARD=teensy40 ...`). For VS Code, this is set in `cmake-kits.json`.

'TEENSY_CORES_ROOT' points to the 'cores' directory cloned as a submodule, but this can be overridden if using a submodule is not desired or a different cores library is preferred.

## Flashing code to the Teensy

It is easiest to use `teensy_loader_cli` for this. Flash and reboot tasks are included for use with VS Code.

# PID Control Algorithm

An efficient boost converter should run in CCM with an expected average (base) current of $I_0 = \frac{V_{\text{target}}}{V_{\text{in}}} I_{\text{load}}$. We adjust this base current based on slow changes in the load current to maintain good efficiency. The energy we expect to deliver this cycle is $2L I_0 \Delta I$, where $\Delta I = I_L - I_0$. We stop charging the inductor when this energy is higher than our target. The PID target energy is the energy difference between our target and the current stored capacitor energy, scaled by a proportional constant, plus an integral term (sum of these differences over time), plus a derivative term for the expected load energy use during discharging. We then switch back when the inductor current drops below $I_0 - \Delta I$, unless we overshoot the target voltage, then switching back is also controlled by the PI energy value.

# Prototype Limitations

The breadboard prototype is limited to low-power applications (<1 W). This is due to a combination of issues stemming from an inability to effectively measure inductor current, since I did not use a proper current-sense amplifier and PCB layout. The inductor current was instead estimated by measuring the switching voltage, which has two main problems:

1. **Drift** My estimate of current will drift from the true value if I run in CCM too long. Running a DCM cycle resets the current to zero and somewhat fixes this problem.
2. **Changing Inductance** Inductance changes with current and temperature in a way that is hard to account for. Thus, using inductance to estimate the current will lead to an estimate that is too small, leading us to charge the inductor too long. This can result in saturating the core, which leads to large waste power and causes the circuit to fail.

# Future Improvements

 - Measure load current directly instead of estimating
 - Measure and account for changes in effective inductance and capacitance
   due to current, voltage, and temperature changes
 - Use FPGA for the control logic for increased efficiency
 - Add switches to allow adjustable output capacitance based on
   voltage and current requirements
