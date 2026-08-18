# Host algorithm tests

These tests compile only the platform-independent measurement modules and feed them simulated 12-bit ADC frames. They verify harmonic identification, frequency refinement, joint tone fitting, calibrated reconstruction, true RMS, and guard-band jammer classification.

Run:

```bash
make clean run
```

The test does not emulate STM32 HAL, DMA timing, the analog filter, or the TJC display.
