# CPU Validation Suite

Runs randomised tests on a real x86 CPU, checks every result against an independent
reference, and reports exactly what failed so the failure can be repeated.

## Run it

Needs Linux or WSL on an x86-64 PC, with `gcc`, `make` and `python3`.

```bash
make
python3 run.py                # all tests, all cores
python3 run.py --rounds 5     # more rounds, new random inputs
python3 run.py --demo-fault   # add a fake error and check it is caught
python3 run.py --seed 1234    # repeat an earlier run
```

## Test plan

**Goal:** check that basic CPU operations give correct results on every core.

| Test | What is tested | Checked against | Why |
|---|---|---|---|
| `int` | 64-bit multiply, divide, remainder | Shift-and-add multiply, shift-and-subtract divide | The reference avoids the multiplier and divider |
| `fp` | Double add, multiply, divide | Integer arithmetic | Small whole numbers are exact in a double, so no rounding |
| `asm` | `ADD`/`ADC` and `MUL` in x86 assembly | The same sums in C | Tests the carry flag and full 128-bit results |
| `avx2` | 8-lane integer add and multiply | One number at a time | A fault could affect a single lane |
| `mem` | Write and read back 32 MB | The known pattern | Larger than a desktop L3 cache (6 MB on an i5-4590), and every bit is tested as 0 and 1 |

**Pass:** every result matches exactly.
**Fail:** any mismatch. The log gives the core, test, seed, iteration, inputs, expected and
actual values, and which bits differ.
**Skip:** the CPU does not support the feature.

## Debugging a failure

1. The runner replays the failure with the same seed.
2. Same failure again: likely repeatable, so try other cores and fewer iterations.
3. Different result: likely intermittent, so look at temperature, voltage or memory.
4. `diff` shows the wrong bits. One wrong bit points to a different cause than many.

## Results

First run: 27 December 2026, on a cloud Linux VM (Google Colab).

| | |
|---|---|
| CPU | Intel Xeon @ 2.20GHz (family 6, model 79, stepping 0) |
| Cores visible | 2 virtual cores |
| AVX2 | Yes |

| Run | Tests run | PASS | FAIL | Master seed |
|---|---|---|---|---|
| Normal, 5 rounds | 50 | 50 | 0 | 2730341530 |
| Fake error added | 10 | 9 | 1 (expected) | 3280872342 |

The fake error flipped one bit in a floating-point multiply on core 0. The suite caught it
and got the same failure when it replayed the seed:

```
FAIL op=fmul iter=1000 in1=0x00000000009de966 in2=0x0000000000791455
expected=0x00004aafdbe076de got=0x00004aafdbe0765e diff=0x0000000000000080
```

`diff=0x80` means only bit 7 was wrong, which is the bit that was flipped.

Next: run on a physical Intel Core i5-4590.

## Limits

- In a VM (WSL, Colab), core numbers are virtual cores, not physical ones.
- On server CPUs the L3 cache can be larger than 32 MB, so the memory test may stay in cache.
- It samples random inputs, so a pass does not prove the CPU has no bugs.
- The memory test goes through the caches and does not target specific RAM cells.
