# systems-components-suite

## Overview
This repository contains a collection of core operating systems components built from scratch to explore low-level systems programming concepts. The focus of this suite is to gain hands-on understanding of how modern operating systems handle program execution, process management, scheduling, multithreading, and shell behavior using Linux and POSIX system calls.

Each component is implemented independently to study design choices, correctness, and performance trade-offs.

---

## Components

### SimpleLoader
- Implements a minimal executable loader for running user programs
- Explores executable formats, memory mapping, and program startup

### SimpleSmartLoader
- An enhanced program loader with optimized and lazy loading mechanisms
- Focuses on efficient memory usage and demand-based loading concepts

### SimpleMultithreader
- A lightweight multithreading library built from scratch
- Demonstrates thread creation, synchronization, and shared memory usage

### SimpleScheduler
- CPU scheduling simulations including Round Robin scheduling
- Explores time slicing, fairness, and scheduling policies

### SimpleShell
- A Unix-like shell implementation
- Supports command execution, piping, and basic process management using `fork`, `exec`, and `wait`

### EGOS (Educational OS Components)
- Experimental educational operating system components
- Designed to understand modular OS design and low-level abstractions

---

## Tech Stack
- **Languages:** C, C++
- **Platform:** Linux
- **Concepts:**  
  - Process and thread management  
  - ELF loading and execution  
  - CPU scheduling algorithms  
  - Inter-process communication (IPC)  
  - POSIX system calls  



