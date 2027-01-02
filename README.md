# BLE Robotic Arm Controller

Firmware in C for a 5-axis robotic arm with gripper (SO-ARM101, 6× Feetech STS3215 serial servos), controlled and supervised over Bluetooth Low Energy.

> **Status: work in progress, honestly.** The full software stack runs on the two real boards, but against a **simulated arm** — no physical servo has been driven yet. Hardware integration (servo bench, calibration, demo) is the next step. Everything below distinguishes what is validated on boards from what is only tested on PC.

## Architecture

```
PC / smartphone (Web Bluetooth)
        │  BLE, custom GATT service
NUCLEO-WB09KE (STM32, Cortex-M0+) — BLE ⇄ UART gateway, no authority over the arm
        │  UART 115200, COBS + CRC-16, ACK/retry, heartbeat
FPB-RA4E2 (Renesas, Cortex-M33, FreeRTOS) — sole authority: trajectories, kinematics, safety
        │  UART 1 Mbit/s, half-duplex
6× STS3215 servos on a single-wire TTL bus, 7.4 V rail cut by a hardware e-stop
```

A dependency-free Web Bluetooth interface (WebGL2 3D view) drives the arm from a PC, with a simulation mode that needs no hardware. Moves can be recorded to CSV and plotted (`tools/plot`).

## Design principles

- **Single authority**: only the RA4E2 commands the servos; the BLE client and gateway are never trusted.
- **Safe state = stop and hold position** (cutting torque would drop the arm); torque is cut only on request or by the hardware e-stop.
- **Refuse, never clamp**: out-of-limit or unreachable targets return an error code.
- **No automatic restart** after a fault: explicit acknowledgement is mandatory.
- **Hardware-independent logic**: frames, trajectories, kinematics, state machine and fault handling call neither FSP nor HAL, and are unit-tested on PC.
- C11, no Arduino, no dynamic allocation after init, fixed-width types.

## What works today (on the real boards, simulated arm)

- 100 Hz control loop under FreeRTOS (command / supervision / link / measurement / console tasks)
- Quintic joint trajectories, straight-line Cartesian moves with analytic inverse kinematics, dead-man jog, teach-and-replay sequences (4 × 32 points), STOP that decelerates along the planned path
- Safety state machine with collision, overload, overheat, undervoltage, silent-servo, link-loss and BLE-client-loss detection
- BLE pairing with 6-digit code (LE Secure Connections), presence watchdog: closing the browser stops the arm
- Settings persisted in data flash, restored after power loss
- Servo bus loopback validated: 50/50 frames intact

## Measured on hardware

| Metric | Result | Target |
|---|---|---|
| Control cycle period | 9 980–10 020 µs | 10 000 ± 100 µs |
| Skipped cycles | 0 / 70 034 | 0 |
| Inverse kinematics, worst case | 49–51 µs | < 200 µs |
| Link task lock hold | ≤ 37 µs (2.5 ms before fix) | < 100 µs |

## Tests & CI

- **616 unit tests** (Unity + CMake) on PC, hardened by deliberate bug injection
- GitHub Actions on every push: tests with sanitizers, ≥ 95 % coverage, cppcheck, both firmwares build

```bash
cmake -S tests -B tests/build
cmake --build tests/build
ctest --test-dir tests/build --output-on-failure
```

## Roadmap

1. Servo test bench: 2 servos, adapter board, e-stop, logic analyser
2. Confirm STS3215 registers/frames on real hardware, measure the bus
3. Measure real servo current before fabricating the V1 power board (KiCad, 24 V in → 7.4 V / 10 A)
4. Print and assemble the arm, calibrate, film the demo

## Documentation

Project documentation and code comments are in French (`docs/`): requirements, architecture, UART protocol, BLE service, wiring, development plan, servo bus, kinematics, and a development journal.
