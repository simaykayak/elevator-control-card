# Five-Floor Elevator ECU

A terminal-based C++17 simulation of a five-floor elevator controller. It uses standard C++ and runs without hardware. The controller drives simulated motor, door, and alarm outputs.

## Build and run

In the folder containing `main.cpp`, run:

```sh
c++ -std=c++17 -Wall -Wextra -Wpedantic main.cpp -o elevator
./elevator
```

## Try a ride

Enter one command per line:

```text
CALL 4
RUN 6100
CALL 3
RUN 15000
QUIT
```

The car starts on floor 0. It stops at floor 3 before continuing to floor 4. `RUN` advances the simulation clock in 10 ms steps. Time stays fixed while you type. For example, `RUN 3000` advances the virtual clock by three seconds and returns to the prompt.

Each floor takes 3 seconds of motor time. The door takes 2 seconds to open, stays open for 2 seconds, and takes 2 seconds to close. Requests are stored in a fixed array for floors 0–4. In motion, the controller serves requests in its current direction before reversing.

| Task | Interval |
| --- | ---: |
| Safety and watchdog | 10 ms |
| Door controller | 50 ms |
| Motor and position controller | 100 ms |
| Status report | 1000 ms |

## Test checklist

Start a fresh program for each row. Enter the commands from left to right on separate lines.

| Test | Commands | Expected result |
| --- | --- | --- |
| Travel from 0 to 4 | `CALL 4`, `RUN 12100` | Floor 4 is reached and the motor stops. |
| Call arrives during travel | `CALL 4`, `RUN 6100`, `CALL 3`, `RUN 15000` | Floor 3 is served before floor 4. |
| Door interlock | `CALL 0`, `CALL 4`, `RUN 6000`, `STATUS`, `RUN 100` | At 6000 ms the door is closing and the motor is stopped. At 6100 ms the door closes and the motor starts. |
| Overload | `WEIGHT 631`, `CALL 4`, `RUN 1000`, `WEIGHT 630`, `RUN 100` | The motor stays stopped at 631 kg and can start at 630 kg. |
| Door lock fault | `CALL 4`, `RUN 200`, `FAULT DOOR_LOCK`, `STATUS` | The motor stops at 200 ms. The alarm reports `DOOR_LOCK`. |
| Watchdog timeout | `CALL 4`, `RUN 100`, `STALL 510` | The watchdog trips at 610 ms, stops the motor, and latches the fault. |
| Fault recovery | `CALL 4`, `RUN 200`, `FAULT DOOR_LOCK`, `RESET`, `CLEAR DOOR_LOCK`, `RUN 1000`, `RESET`, `RUN 100` | The first reset is rejected. Clearing the fault input leaves the motor stopped. Motion resumes after the second reset. |

To test an obstruction, enter `CALL 0`, `RUN 4100`, `OBSTRUCTION ON`, then `RUN 50`. The closing door starts reopening. Use `OBSTRUCTION OFF` to clear the virtual sensor.

To try other faults, start moving, then use `FAULT POSITION`, `FAULT MOTOR_FEEDBACK`, or `FAULT ESTOP`. Use `CLEAR <name>` to restore the simulated input and `RESET` to acknowledge the fault. After a watchdog trip, use `RUN 100` to let the control task run again before resetting. If a fault stops the elevator between floors, the simulation resumes the interrupted segment before serving another request.