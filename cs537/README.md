# CS537 — Introduction to Operating Systems

Spring 2026. Two kinds of work sit in this tree: straight C on Linux, and the teaching OS xv6. xv6 runs under QEMU inside the course Docker container. Solutions are in `projects/`.

C · xv6 · POSIX threads · Docker

## Projects

| | What it is |
| --- | --- |
| [p1](projects/p1) | C programming practice |
| [p2](projects/p2) | An xv6 system call |
| [p3](projects/p3) | A shell, `wsh`, including pipelines |
| [p4](projects/p4) | `wmap` and `wunmap`, including partial unmap and file-backed mappings, plus `getwmapinfo` and `getpgdirinfo` |
| [p5](projects/p5) | A thread-pool library and a binary search tree with fine-grained locking |
| [p6](projects/p6) | Extended file attributes and their system calls on the xv6 file system |
| [p7](projects/p7) | A mini container library and four runtimes for the test programs |

Each project folder has the assignment write-up and the solution sources. Staff tests live next to the solution.

## Environment

This folder also contains the environment used to develop those solutions and to run the tests. It has the files for a Docker container where the code and the tests run. Standard C assignments use a Linux environment with the C standard library and POSIX. xv6 assignments run the OS inside QEMU, which runs inside that container.

After the container is up, a `cs537-projects/` directory is shared between the host and the container. Edit on the host, then compile and run inside the container.

### Install and bring up the container

- [Linux](linux.md)
- [Windows](windows.md)
