# Controller Tester

Controller Tester v1.00 - by Richard (Saber)

WHAT IT IS
Controller Tester is a diagnostic tool for your PS3 controllers. It draws a full controller on screen and shows you, live, exactly what your pad is doing: every button press, both analog sticks, and the analog triggers. Reach for it when a stick feels drifty, a button feels dead, or you want to check a pad you just bought or paired.

HOW IT WORKS
- Every button lights up the moment you press it - d-pad, face buttons, L1/R1, SELECT/START, L3/R3.
- Both sticks are drawn as position dots inside their deadzone rings, with numeric X/Y readouts, so you can see drift you'd never feel and check whether a stick returns to true center.
- L2 and R2 show analog value bars, so you can watch the full trigger range instead of just on/off.
- Works with pads 1-4: press START on any connected pad and the view follows it. Unplug a pad and the view falls back cleanly to the next one.
- Shows the pad's device ID (VID/PID), so you can confirm a DualShock 4 or DualSense coming through DS45Pad is really what the console sees.
- A rest filter keeps the readouts steady: sticks sitting inside the deadzone read a clean center instead of jittering numbers.
- Exit any time by holding START+SELECT for 1.5 seconds, or quit from the XMB like any app.

WHY IT'S BETTER
- No guesswork: drift and dead buttons show up as numbers and lights, not feelings.
- Honest about its limits: the PS button is grabbed by the system before any app can see it, and the pad libraries available to homebrew expose no battery readout - so the app says so on screen instead of faking either one.
- Small, fast, and single-purpose: it does one job, right on the console, with the pad in your hands - no PC needed.

NOTES
- Works with DualShock 3 natively, and with DualShock 4 / DualSense controllers through DS45Pad.

Requirements: PS3 with CFW or HEN.

## Build

Built with PSL1GHT + SDL2.

```
make pkg
```

Host-side unit tests for the pad model live in `tests/` (`make host-test`).

## Credits

by Richard (Saber)

## Community

- Discord server: https://discord.gg/kxjXMva2NG
- Discord: unosdoppleganger

Contributors: Saber (Muse) — contributor
