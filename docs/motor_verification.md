# Motor Control Hardware Verification

## 1. Test Information

| Field | Value |
|---|---|
| MCU | STM32F401RCT6 |
| Drivers | 2 × L298N |
| Motors | 4 × TT DC motors |
| Motor supply | Approximately 7.4 V |
| SYSCLK | 84 MHz, PLL from HSI |
| PWM target | 10 kHz |
| Test equipment | ST-LINK, VS Code debugger, visual inspection |
| Firmware commit | |

## 2. Stage A — PWM Configuration

**Configuration:** `TEST_STAGE = 1`

**Motor power:** OFF

Verify initialization and timer configuration.

| Motor | Timer channel | Target | Calculated PWM | Pass/Fail |
|---|---|---|---|---|
| Front left | TIM3_CH1 | 10 kHz | 10 kHz | Pass |
| Front right | TIM2_CH2 | 10 kHz | 10 kHz | Pass |
| Rear left | TIM1_CH1 | 10 kHz | 10 kHz | Pass |
| Rear right | TIM1_CH3 | 10 kHz | 10 kHz | Pass |

For edge-aligned, up-counting PWM:

\[
f_{PWM}=\frac{f_{TIM}}{(PSC+1)(ARR+1)}
\]

### Register checklist

- [ x ] `PSC` and `ARR` configured for the intended PWM frequency.
- [ x ] TIM1, TIM2 and TIM3 counters enabled.
- [ x ] Correct PWM modes configured in `CCMR1` and `CCMR2`.
- [ x ] Expected output polarity configured in `CCER`.
- [ x ] Required output channels enabled in `CCER`.
- [ x ] TIM1 `BDTR.MOE` enabled.
- [ x ] Initial compare registers are zero after stopping all motors.

| Field | Observed |
|---|---|
| `test_config_passed` | 1 |
| TIM1 PSC / ARR | 0 / 8399 |
| TIM2 PSC / ARR | 0 / 8399 |
| TIM3 PSC / ARR | 0 / 8399 |

## 3. Stage B — PWM Duty Commands

**Configuration:** `TEST_STAGE = 2`

**Motor power:** OFF

Commands are applied to all four PWM channels. Inspect `test_records[]` after execution.

| Test ID | Requested duty | Expected behavior | Observed CCR values (FL / FR / RL / RR) | Pass/Fail |
|---|---|---|---|---|
| 201 | 0% | All compare values zero | 0 / 0 / 0 / 0 | Pass |
| 202 | 25% | 25% duty configuration | 2100 / 2100 / 2100 / 2100 | Pass |
| 203 | 50% | 50% duty configuration | 4200 / 4200 / 4200 / 4200 | Pass |
| 204 | 75% | 75% duty configuration | 6300 / 6300 / 6300 / 6300 | Pass |
| 205 | 100% | Full-duty configuration | 8400 / 8400 / 8400 / 8400 | Pass |
| 206 | 25% | All compare values decrease | 2100 / 2100 / 2100 / 2100 | Pass |
| 207 | 0% | All compare values return to zero | 0 / 0 / 0 / 0 | Pass |

### Verification

- [ x ] All four CCR values respond to duty commands.
- [ x ] Compare values increase with requested duty.
- [ x ] Compare values decrease when duty is reduced.
- [ x ] Zero duty produces the expected stopped configuration.
- [ x ] Each compare value is consistent with the corresponding ARR.
- [ x ] `test_api_passed = 1`.

For PWM mode 1 with the expected active-high configuration, compare values are related to the period in code by:

\[
CCR \approx \frac{Duty}{100} * (ARR+1)
\]

## 4. Stage C — Individual Motor Behavior

**Configuration:** `TEST_STAGE = 3`

**Motor power:** ON.

Set `TEST_MOTOR_SELECTION` to 0, 1, 2, 3, or 4.

| Selection | Motor |
|---|---|
| 0 | Front left |
| 1 | Front right |
| 2 | Rear left |
| 3 | Rear right |
| 4 | All four, tested sequentially |

### Test sequence

Each selected motor executes the following sequence.

| Test ID | Command | Expected behavior | Observed / Pass/Fail |
|---|---|---|---|
| 301 | 0% | Remains stopped | Pass  |
| 302 | +25% | Motor whistles | Pass |
| 303 | +50% | Motor whistles | Pass |
| 304 | +75% | Duty increases | Pass |
| 305 | +100% | Brief full speed | Pass |
| 306 | +75% | Duty decreases | Pass |
| 307 | 0% | Motor stops | Pass |
| 308 | +75% | Starts from zero | Pass |
| 309 | 0% | Motor stops | Pass |
| 310 | +75% | Starts again | Pass |
| 311 | +100% | Duty increases | Pass |
| 312 | 0% | Duty decreases to stop | Pass |
| 313 | +80% | Positive rotation | Pass |
| 314 | −80% | Direct reversal | Pass |
| 315 | +80% | Reverse back | Pass |
| 316 | −70% | Negative rotation, lower duty | Pass |
| 317 | 0% | Stop | Pass |
| 318 | +100% | Runs before explicit stop | Pass |
| 319 | `motor_stop()` | PWM zero and both direction inputs low | Pass |

### Reversal inspection

- [ x ] The reversal branch is reached for opposite-sign commands.
- [ x ] Firmware writes zero PWM compare before changing direction.
- [ x ] The intended 100 µs delay is requested.
- [ x ] The direction GPIOs receive the intended values.
- [ x ] PWM is restored at the requested duty.
- [ x ] Unloaded motor reversal works without obvious abnormal behavior.

The sequence and register writes are checked in code and stm32 register view. The 100 µs timing is not independently measured.

## 5. Stage D — Four-Motor Integration

**Configuration:** `TEST_STAGE = 4`

**Motor power:** ON

| Test ID | FL | FR | RL | RR | Expected behavior | Pass/Fail |
|---|---:|---:|---:|---:|---|---|
| 401 | +80 | +80 | +80 | +80 | All forward | Pass |
| 402 | -80 | -80 | -80 | -80 | All reverse | Pass |
| 403 | +80 | +80 | +80 | +80 | All forward again | Pass |
| 404 | +80 | 0 | +80 | 0 | Left side only | Pass |
| 405 | 0 | 0 | 0 | 0 | All stop | Pass |
| 406 | 0 | +80 | 0 | +80 | Right side only | Pass |
| 407 | 0 | 0 | 0 | 0 | All stop | Pass |
| 408 | +80 | +70 | +90 | +100 | Independent duty values | Pass |
| 409 | +80 | 0 | 0 | 0 | Front left only | Pass |
| 410 | 0 | +80 | 0 | 0 | Front right only | Pass |
| 411 | 0 | 0 | +80 | 0 | Rear left only | Pass |
| 412 | 0 | 0 | 0 | +80 | Rear right only | Pass |
| 413 | 0 | 0 | 0 | 0 | Explicit stop all | Pass |

### Integration checklist

- [ x ] All four motors rotate in their defined positive direction.
- [ x ] All four motors rotate in their defined negative direction.
- [ x ] Only left motors respond to left-side commands.
- [ x ] Only right motors respond to right-side commands.
- [ x ] Different duty commands affect the intended motors independently.
- [ x ] Selecting one motor does not unintentionally activate another.
- [ x ] `motors_stop_all()` stops active motor drive.
- [ x ] `test_api_passed = 1`.

<!-- ## 6. Basic Safety Verification

These checks require physical inspection or observation in addition to the test application.

| Test | Expected | Result |
|---|---|---|
| Safe MCU startup | No unintended motor activation | NOT TESTED |
| Hardware enable-line state | Defined safe state during reset | NOT TESTED |
| Zero duty | PWM command inactive | NOT TESTED |
| Individual stop | Selected motor's drive inputs inactive | NOT TESTED |
| Stop all | All motor-drive commands inactive | NOT TESTED |
| Physical power cutoff | Motor supply can be disconnected immediately | NOT TESTED |

### Not yet implemented or fully verified

- 200 ms communication-command timeout.
- Independent watchdog.
- Duty ramping.
- Fault-state handling and recovery.
- USB disconnection safety.

These are future safety milestones, not results from this test application.

## 7. Issues and Observations

| Test ID | Motor / module | Observation | Action / status |
|---|---|---|---|
| | | | |

## 8. Final Results

| Stage | Result | Firmware commit |
|---|---|---|
| A — PWM configuration | NOT TESTED | |
| B — PWM duty commands | NOT TESTED | |
| C — Individual motors | NOT TESTED | |
| D — Four-motor integration | NOT TESTED | |
| Manual safety checks | NOT TESTED | |

**Overall result:** NOT TESTED

### Verification limitations

- Actual PWM frequency and duty-cycle accuracy were not independently measured.
- Actual direction-reversal dead time was not measured.
- No encoder feedback is available for quantitative speed verification.
- Debugger register values establish configuration, not physical signal timing.
- `test_api_passed` indicates completion without detected API errors, not successful physical verification.
- The full communication and motor safety mechanisms remain pending.

**Next milestone:** Complete wiring and README documentation, then begin TinyUSB CDC integration. -->
