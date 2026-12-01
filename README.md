# FPV Stunt Detector

Names 30 freestyle tricks on your Betaflight OSD the moment you land them. A tiny RP2040-Zero on one spare UART, four wires. Works with HDZero digital and analog. Probably works with other digital systems too. 

> **One power source at a time.** Never connect the quad's battery and the board's USB-C together.

## Get it running

1. **Download** a `.uf2` from [Releases](https://github.com/knifedgeFPV/fpv-stunt-detector/releases/latest). Start with `stunt_detector_v1.0.uf2`.
2. **Flash:** hold BOOT, plug in USB-C, drag the `.uf2` onto the `RPI-RP2` drive.
3. **Wire** 4 wires to a spare UART:

   ![Wiring](wiring.png)

4. **Betaflight:** Ports tab, MSP on at 115200 for that UART. OSD tab, tick Custom messages 1 to 4. Save.

Full setup, the 30 tricks and troubleshooting: [README.txt](README.txt).
Source code and a blank companion-computer template: [`source/`](source).
Video tutorial: [YouTube @knifedgeFPV](https://www.youtube.com/@knifedgeFPV).

MIT licence. Use at your own risk.
