English | [Polski](README.pl.md)

# avr-evb-labs

![A photo of the EvB 4.3 board. The digits of its display light up one after another, then faster, until C-01 stands still. Next to it the pins of the ATmega32](docs/assets/banner.webp)

[![CI](https://github.com/hapole0n/avr-evb-labs/actions/workflows/ci.yml/badge.svg)](https://github.com/hapole0n/avr-evb-labs/actions/workflows/ci.yml)
[![License: MIT](https://img.shields.io/badge/license-MIT-000080)](LICENSE)
![ATmega32](https://img.shields.io/badge/ATmega32-16%20MHz-008080)
![C11](https://img.shields.io/badge/C-gnu11-808080)

Three programs in C for a red board with an ATmega32: a timer, a voltage recorder and a frequency counter. They are three projects of our group from autumn 2026 and ran on the real board in class. Later they were written again as small modules, together with 86 tests and a simulated board, on which the tests press the buttons, type into the terminal and read the display.

The simulation found a fault that nobody noticed in class. When our counter measured a period, every reading was right up to 50 kHz. Between 80 and 200 kHz about one reading in 120 was wrong, and from 300 kHz on all of them: the counter took two or more periods for one. The new version is right up to 650 kHz.

![The counter measures 12,345 Hz: display, terminal and input signal](docs/assets/counter.webp)

The photo is real and was taken with the display dark. The light is drawn: every segment lights when the simulated chip switches it on. The film shows the new program in the simulator, not on the board.

## On the real board

![Left: the computer in class and the board. Right: the display with 05 and the sign of the pause, and the message of AVR Studio](docs/assets/class.webp)

This is project 1 in class on 17 December 2026. The terminal says `S1 - Pauza, czas: 0min 36sek`, the display shows the interval 05 and two bars for the pause.

| | Real board, in class | Simulator, now |
|---|---|---|
| Class versions in `coursework/` | yes, all three projects | yes, the hex files that AVR Studio built in class on 17 December |
| New programs in `firmware/` | **no** | yes, all tests |

On the board we checked the functions one by one. Measured values and the name of the loaded file were not written down. The numbers below come from the simulator, the sizes from the compiler.

## The three programs

| Project | What it does | Dates in class |
|---|---|---|
| 1, `timer.c` | Counts 5, 10, 35 or 42 minutes up or down in steps of 250 ms. Buttons for start, pause, direction and end, the same from the terminal | 5, 12 and 26 November |
| 2, `recorder.c` | Asks for the number of series, the channels and the spacing, checks every answer, then samples voltages without floating point numbers | 26 November, 3 December |
| 3, `counter.c` | Frequency with a gate of 1, 2 or 5 s, number of events, period with a clock of 16, 8 or 1 MHz. Keeps its set-up in EEPROM | 10 and 17 December |

The new programs answer in the same words as the old ones, in Polish. A test plays one script of presses and commands on the class hex file and on the new one, then compares every line of the terminal and the display.

## Results

| | Class version | Now |
|---|---:|---:|
| Highest tested frequency at which all 120 periods were right | 50 kHz | 650 kHz |
| Answers to 40 pasted commands | 4 | 40 |
| Time shown after 8 s of work with 40 short pauses | 10 s | 8 s |
| Edges counted in 1 s at 1 MHz | 1,000,000 to 1,000,001 | 1,000,000 |
| RAM of timer, recorder, counter (of 2,048 bytes) | 789, 1,222, 85 | 186, 219, 183 |
| Flash of timer, recorder, counter (of 32,768 bytes) | 4,780, 5,944, 5,584 | 3,098, 4,206, 5,168 |

`python tools/measure.py` measures this again and writes [results.json](results.json). Only the RAM of the class version is a fixed number there: it was read from files of AVR Studio that are not in the repository, because they contain folder names of the computer in class.

![Measured period divided by the true one, from 1 kHz to 1 MHz](docs/assets/period.png)

Every point is ten readings. In a longer run with 120 readings per frequency the class version had none wrong at 50 kHz, one each at 80, 100, 150 and 200 kHz, 73 at 250 kHz and all 120 at 300 and 400 kHz. The new version had none wrong up to 650 kHz and six at 800 kHz.

The class version starts an interrupt at every edge. The next edge has to wait until the interrupt is over, and with a short period it is overwritten by the one after it. The new version first tries a loop with the interrupts off, for at most some 40 microseconds. When two edges come in this time, the period is ready. When they do not, the period is long enough for the interrupt.

## Why the display needs an interrupt

![The display 500 times slower: one digit after another, and the lines of the pins](docs/assets/multiplex.gif)

The four digits share their eight segment lines. Only one digit may be on, and after a millisecond the next one takes its turn. In 4 ms every digit has been lit once, so the display is refreshed 250 times a second.

If the main program did this, it would have to come back every millisecond. But it waits: for a button to be released, for a character to leave, for the end of a measurement. During such a wait one digit would stay on and three would be dark. So timer 2 interrupts the program 1000 times a second and the interrupt moves the display on.

![One interrupt with its clock cycles](docs/assets/interrupt.png)

The interrupt of the counter takes 142 of the 16,000 cycles of a millisecond, 0.89 percent of the time. All digits go dark before the segments change. Without these 13 cycles the old digit would show the pattern of the new one for a moment.

A longer interrupt leaves less time for the program. Measured with a delay put into it:

![Time left for the program and refresh of the display against the length of the interrupt](docs/assets/longer_interrupt.png)

| Interrupt | Time left for the program | Refresh | Timer after 5 s |
|---:|---:|---:|---|
| 6 µs | 99.4 % | 250 Hz | 5 s |
| 506 µs | 49.4 % | 250 Hz | 5 s |
| 956 µs | 4.4 % | 250 Hz | 5 s |
| 1,006 µs | 0.04 % | 248 Hz | the start command was not even read |
| 2,006 µs | 0.02 % | 125 Hz | the same |

At 956 microseconds everything still works. With 50 more the next interrupt is waiting before the last one ends, and the program gets one instruction in between. The display still looks fine at that point. A display that works therefore says nothing about the rest of the program.

## How the counter works

```mermaid
flowchart LR
    IN["input f/L/T"] --> T1["timer 1 counts edges (T1)"]
    IN --> ICP["timer 1 stamps the time (ICP1)"]
    T2["timer 2, every 1 ms"] -->|opens and closes the gate| T1
    T2 --> DISP["next digit"]
    T1 --> MAIN["main program"]
    ICP --> MAIN
    MAIN -->|ring buffer and interrupt| TX["terminal, 9600 bit/s"]
    RX["typed character"] -->|interrupt and ring buffer| MAIN
```

The gate opens and closes in the first lines of the timer 2 interrupt, so its length is a whole number of milliseconds of the crystal. In the millisecond before each edge of the gate the receive interrupt is off. A character that arrives then waits in the hardware and cannot shift the gate.

The timer is a small state machine without any hardware in it (`logic/stopwatch.c`), so a test on the PC runs all four intervals to the end in milliseconds:

```mermaid
stateDiagram-v2
    [*] --> Stop
    Stop --> Running: S1
    Running --> Pause: S1
    Pause --> Running: S1
    Running --> Signal: maximum, zero or S5 for 1 s
    Pause --> Signal: S5 for 1 s
    Signal --> Stop: LED3 has blinked 3, 5 or 1 times
```

## The message about the memory

On 17 December AVR Studio refused the first complete version of project 3: "The contents of the objectfile exceeds the maximum program memory of the device". The next version has a small function in place of `sprintf` and all texts in flash. Built with avr-gcc 7.3.0 it went from 8,286 to 5,474 bytes and from 792 to 85 bytes of RAM. AVR Studio in class made 5,584 bytes of the same source. That version worked on the board.

![Flash and RAM of all versions](docs/assets/memory.png)

The size does not explain the message. The chip has 32,768 bytes, and 8,286 fill a quarter of it. Built with avr-gcc 7.3.0 the program is 94 bytes above 8,192, which looks like a tool set to a smaller chip, but there is no proof of that.

## What went wrong and what I changed

| Problem | Found by | Change |
|---|---|---|
| Class version takes two to nine periods for one, from 300 kHz on in every reading | sweep of the input in the simulator | loop for short periods, interrupt for long ones |
| Commands were lost while the board was printing, 36 of 40 | pasted text in a test | ring buffers and interrupts in both directions |
| The 250 ms steps ran on during a pause, so 40 pauses added 2 s | test with short pauses | the milliseconds inside a step stop too |
| Texts of the terminal filled the RAM, project 2 used 1,222 of 2,048 bytes | `avr-size` | all texts stay in flash |
| The simulated terminal was 17 times too slow | time between two characters | simavr 1.6 does not know that UBRRH and UCSRC share an address, `sim/evb.c` sets the speed |
| Three edges too many in every second at 1 MHz | both versions had the same error | simavr goes on counting after the timer is stopped, `sim/evb.c` keeps the edges away |

## Run it

Ubuntu 24.04 or Debian:

```bash
sudo apt install gcc-avr binutils-avr avr-libc libsimavr-dev gcc make python3-venv
git clone https://github.com/hapole0n/avr-evb-labs && cd avr-evb-labs
python3 -m venv .venv && . .venv/bin/activate
pip install -e ".[dev]"
make -C firmware        # three hex files and their sizes
pytest                  # three to five minutes
```

Your own experiment:

```python
from evbsim import Board

board = Board("firmware/build/counter.hex")
board.wait_for("instrukcje.")
board.generator(12_345)  # Hz on the input f/L/T
board.type("F")  # frequency, gate of 1 s
board.run(200)  # milliseconds
print(board.display())  # C-01
board.type("S")
board.wait_for("Pomiar zakonczony")
print(board.text)
```

On a real board: `make -C firmware flash APP=counter PROGRAMMER=usbasp`. This command has not been tried, in class we used a bootloader and the program AND-Load.

## Structure

```text
firmware/logic     state machines, parsing, arithmetic, no registers, compiled for the PC too
firmware/drivers   display, serial port, tick, converter, timer 1, EEPROM
firmware/apps      timer.c, recorder.c, counter.c
sim/               evb.c: the board around simavr, evbsim: Python on top of it
tests/             86 tests: logic against models, programs on the simulated board, class versions
tools/             measure.py, films.py, charts.py and the drawing style
coursework/        the files from class, unchanged
```

## Limits

- The new programs have not been on the real board yet.
- simavr notices an input edge only between two instructions. Periods scatter by up to four clock ticks there, the chip stamps them exactly.
- Above 650 kHz a period can be wrong without a warning. For such signals use F, G or H. The measurements here end at 1 MHz.
- When a period is longer than 5 s, the counter can report that there is no signal, because it waits 10 s for two edges and then gives up.
- The buffer of the serial port has 64 places. When more than about 60 characters are pasted at once, the rest can be lost.
- simavr says nothing about voltages, contact bounce or a bad USB cable. The bounce in the tests is made by the test.
- S5 sits on the signal input. When a generator is connected, do not press it.

## About

Course Intelligent Transducers, master's degree, Lublin University of Technology, autumn 2026. Team: Oleh Kropyva, Illia Lipsha, Ihor Paukov. The new firmware, the simulated board and the tests are from December 2026.

The files in `coursework/` were put into git in December 2026, each commit carries the date of its file. The dates of three intermediate versions (5 and 12 November, 10 December) come from their names, because copying had changed the time of the files; their hour is the hour of the class. The photos in `docs/photos` were added in December 2026 too, and a mark on the computer is blurred there. Everything else carries the day on which it was written.

`avr-gcc` 7.3.0 builds six of the hex files again from their sources, byte for byte, and a test checks it. The three files `final_avr_studio.hex` were built in class with another version of the compiler, all numbers of the class version are measured on them.

[MIT](LICENSE) for the code. Short pieces marked `[szablon]` in `coursework/` come from the skeleton given in the course and are not covered by it. The instructions of the course are not in this repository. Fonts in `tools/style/fonts`: SIL Open Font License.

Films in full quality are in the [release](https://github.com/hapole0n/avr-evb-labs/releases).

Oleh Kropyva, mail@kropyva.com
