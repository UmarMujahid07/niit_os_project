# NIIT OS Simulator

A teaching-purpose **Mini Operating System Simulator** developed in C++17 for the Operating Systems.

The project integrates CPU scheduling, POSIX process management, thread synchronization, deadlock handling, memory allocation, and disk scheduling into one menu-driven application.


## Project Overview

The NIIT OS Simulator demonstrates fundamental operating system concepts through practical implementations and simulations.

It models:
- Six processes (P1–P6)
- Three resource types (A, B, C)
- Five initial memory holes
- Disk tracks ranging from 0–199
- External input files for workload and resource-state data

The application provides an interactive menu to execute individual subsystems or run all demonstrations through an automation script.

## Features and Implemented Concepts

### 1. CPU Scheduling

Six CPU scheduling algorithms are implemented:

| Algorithm | Type | Description |
|---|---|---|
| FCFS | Non-preemptive | Executes processes in arrival order |
| SJF | Non-preemptive | Selects the process with the shortest burst time |
| Priority | Preemptive | Selects the highest-priority process (lower numeric value) |
| Round Robin | Preemptive | Uses a time quantum of 3 |
| LJF | Non-preemptive | Selects the process with the longest burst time |
| LRTF | Preemptive | Selects the process with the largest remaining time |

The simulator calculates:
- Completion Time (CT)
- Turnaround Time (TAT)
- Waiting Time (WT)
- Average Waiting Time
- Context Switches
- Gantt Chart execution intervals

### 2. Process Management

Demonstrates actual POSIX process creation and termination using:
- `fork()` — creates child processes.
- `waitpid()` — waits for child process termination.
- Process IDs and exit-status logging.
- Monotonic termination tick recording.

The implementation also accounts for the POSIX limitation that a normal child exit status exposes only its lowest 8 bits.

### 3. Thread Synchronization

Includes practical demonstrations of:

**Producer–Consumer Problem**
- Three producer threads.
- Two dispatcher/consumer threads.
- Bounded buffer capacity of three.
- Semaphores (`sem_t`) and mutex-based synchronization.
- Sentinel values for clean thread shutdown.

**Reader–Writer Problem**
- Multiple reader threads.
- A writer thread.
- Turnstile mutex to prevent readers from overtaking a waiting writer.
- Shared process-table updates.

**Race Condition Demonstration**
- Compares synchronized and unsynchronized access to a shared counter.
- Demonstrates how concurrent execution can produce inconsistent results.

### 4. Deadlock Handling

Implements two major deadlock-management techniques.

**Banker's Algorithm**
- Calculates Need = Max − Allocation.
- Checks resource requests against Need and Available resources.
- Performs safety checks before granting requests.
- Determines safe sequences.

**Deadlock Detection and Recovery**
- Detects processes that cannot complete with available resources.
- Identifies deadlocked processes.
- Selects a recovery victim based on minimum allocated resource units.
- Releases victim resources and continues detection.

### 5. Memory Management

Implements three contiguous memory allocation strategies:

- **Best Fit:** Allocates the smallest suitable memory hole.
- **Worst Fit:** Allocates the largest available memory hole.
- **Next Fit:** Continues searching from the previous allocation position.

The simulator splits memory holes when allocating memory and reports external fragmentation when total free memory is sufficient but no individual hole can accommodate the request.

### 6. Disk Scheduling

Implements four disk scheduling algorithms:

- FCFS
- SCAN
- C-SCAN
- LOOK

The disk contains tracks from 0 to 199, with the initial head position at track 53 and movement in the upward direction.

The simulator displays the disk service order and calculates head movement.

## Technologies Used

| Technology | Purpose |
|---|---|
| C++17 | Core implementation |
| POSIX API | Process creation and management |
| Pthreads | Multithreading |
| POSIX Semaphores | Thread synchronization |
| STL | Data structures and algorithms |
| Makefile | Compilation automation |
| Shell Script | Automated subsystem execution |

## Project Structure

```text
niit_os_project/
│
├── niit_os.cpp
├── Makefile
├── run_all.sh
│
└── inputs/
    ├── jobs.txt
    └── [Banker and detection input files]
```


## Requirements

Before running the simulator, ensure the following are installed:

- Linux environment or Windows Subsystem for Linux (WSL).
- GCC/G++ compiler supporting C++17.
- GNU Make.
- POSIX-compatible threading and semaphore support.

On Ubuntu or WSL, install the required build tools:

```bash
sudo apt update
sudo apt install build-essential
```

Verify the installation:

```bash
g++ --version
make --version
```

## Installation and Execution

### 1. Navigate to the Project Directory

```bash
cd /path/to/niit_os_project
```

Replace the path with your actual project directory.

### 2. Compile the Project

```bash
make
```

Alternatively, compile manually:

```bash
g++ -std=c++17 -Wall -Wextra -pthread niit_os.cpp -o niit_os
```

### 3. Run the Simulator

```bash
./niit_os
```

The interactive menu allows you to select and execute individual OS subsystems.

### 4. Run All Demonstrations

To execute the automated demonstrations:

```bash
chmod +x run_all.sh
./run_all.sh
```

## Actual Test Results

The following results were obtained from the captured execution logs generated by `run_all.sh`.

### CPU Scheduling Results

| Algorithm | Average Waiting Time | Context Switches |
|---|---:|---:|
| FCFS | 13.33 | 5 |
| SJF | 10.17 | 5 |
| Priority (Preemptive) | 12.00 | 6 |
| Round Robin (q=3) | 18.00 | 12 |
| LJF | 15.50 | 5 |
| LRTF | 23.33 | 30 |

**Observed Result:** SJF achieved the lowest average waiting time of 10.17 time units for the tested workload.

These results depend on the workload provided in `inputs/jobs.txt`.

### Banker's Algorithm Results

- Safe sequence: P1 → P3 → P4 → P0 → P2.
- Request P1 (1,0,2): Granted.
- Request P4 (3,3,0): Denied due to unavailable resources.
- Request P0 (0,2,0): Denied because the resulting state was unsafe.

### Deadlock Detection and Recovery Results

- Deadlocked processes detected: P1, P2, P3, P4.
- Selected recovery victim: P1.
- Victim selection cost: 2 resource units.
- Remaining completion order: P0 → P3 → P2 → P4.

*Race-condition results are nondeterministic and may vary between executions.*

## Complexity Analysis

| Algorithm / Module | Time Complexity |
|---|---|
| FCFS, SJF, LJF | O(n²) |
| Preemptive Priority, LRTF | O(T × n) |
| Round Robin | O(T + n) |
| Banker Safety / Detection | O(n² × m) |
| Memory Allocation | O(n × h) |
| Disk FCFS | O(n) |
| Disk SCAN, C-SCAN, LOOK | O(n log n) |
| Producer–Consumer / Reader–Writer | O(number of operations), excluding synchronization overhead |

Where:
- `n` = Number of processes.
- `T` = Total executed CPU time.
- `m` = Number of resource types.
- `h` = Number of available memory holes.

## Learning Outcomes

This project demonstrates practical understanding of:

1. CPU scheduling and process execution.
2. POSIX process creation and termination.
3. Multithreading and synchronization mechanisms.
4. Race conditions and mutual exclusion.
5. Deadlock prevention checks, detection, and recovery.
6. Contiguous memory allocation strategies.
7. Disk scheduling and head movement.
8. Modular programming, polymorphism, and C++ data structures.

## Limitations

- The simulator uses a predefined workload and resource-state inputs.
- Scheduling and resource results depend on the supplied input data.
- The application demonstrates OS concepts rather than implementing a bootable operating system.
- POSIX-specific features require a compatible Linux environment.
- Unsynchronized race-condition results can vary between executions.

## Conclusion

The NIIT OS Simulator combines multiple fundamental operating system concepts into a single C++17 application. By implementing scheduling algorithms, POSIX process management, synchronization mechanisms, deadlock handling, memory allocation, and disk scheduling, the project provides a practical demonstration of how operating system components manage processes and system resources.
