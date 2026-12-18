# UW Coursework

[![C](https://img.shields.io/badge/C-A8B9CC?style=for-the-badge&logo=c&logoColor=black)](https://en.cppreference.com/w/c)
[![C++](https://img.shields.io/badge/C++-00599C?style=for-the-badge&logo=cplusplus&logoColor=white)](https://en.cppreference.com/w/cpp)
[![Python](https://img.shields.io/badge/Python-3776AB?style=for-the-badge&logo=python&logoColor=white)](https://www.python.org/)
[![JavaScript](https://img.shields.io/badge/JavaScript-F7DF1E?style=for-the-badge&logo=javascript&logoColor=black)](https://developer.mozilla.org/en-US/docs/Web/JavaScript)
[![Docker](https://img.shields.io/badge/Docker-2496ED?style=for-the-badge&logo=docker&logoColor=white)](https://www.docker.com/)
[![CUDA](https://img.shields.io/badge/CUDA-76B900?style=for-the-badge&logo=nvidia&logoColor=white)](https://developer.nvidia.com/cuda-toolkit)

Coursework from **UW–Madison Computer Sciences**, collected here with git subtree. Details live in each course folder’s README.

---

## Courses

### [CS537 — Introduction to Operating Systems](cs537)

Spring 2026. C and xv6, built and tested in the course Docker environment.

C · xv6 · POSIX threads · Docker

| Project | What it is |
| --- | --- |
| [p1](cs537/projects/p1) | C programming practice |
| [p2](cs537/projects/p2) | An xv6 system call |
| [p3](cs537/projects/p3) | A shell, `wsh`, including pipelines |
| [p4](cs537/projects/p4) | `wmap` / `wunmap` memory mapping |
| [p5](cs537/projects/p5) | Thread pool and a fine-grained BST |
| [p6](cs537/projects/p6) | Extended file attributes on xv6 |
| [p7](cs537/projects/p7) | A mini container library |

### [CS544 — Big Data Systems](cs544)

Fall 2025. Dockerized services over gRPC, HDFS, Spark, Cassandra, Kafka, and BigQuery.

Python · Docker · gRPC · HDFS · Spark · Cassandra · Kafka · BigQuery

| Project | What it is |
| --- | --- |
| [p1](cs544/p1) | Docker images that pull `gemma3:1b` and summarize a git diff with it |
| [p2](cs544/p2) | gRPC address lookup with an LRU cache |
| [p3](cs544/p3) | Multi-threaded word count to CSV, Parquet, and Arrow |
| [p4](cs544/p4) | Lender gRPC service over MySQL and an HDFS Parquet file |
| [p5](cs544/p5) | Spark and Hive over programming-problem data |
| [p6](cs544/p6) | Weather stations on Cassandra, Spark, and gRPC |
| [p7](cs544/p7) | Kafka producer and consumer for temperature reports |
| [p8](cs544/p8) | GCS, Dataform, and BigQuery |

### [CS559 — Computer Graphics](cs559)

Spring 2026. Seven workbooks and in-class activities: Canvas and SVG, curves, then three.js through Graphics Town.

JavaScript · Canvas · SVG · three.js

Course site: [559-sp26](https://pages.graphics.cs.wisc.edu/559-sp26/)

### [CS566 — Introduction to Computer Vision](cs566)

Homework in Python: image basics, Hough lines, homography and panoramas, focal-stack refocus, optical flow, and color-histogram tracking.

Explore the [GrassVIO research site](https://grassvio.donkeylee.com/) or see the [project files](cs566/project). It scores which visual landmarks to trust in vegetation — ORB, SIFT, HOG, and Bessel–Fourier moments — on Intel RealSense D455f RGB-D and IMU recordings, and compares that filter with OpenVINS. It sits beside a VIO estimator.

Python · NumPy · scikit-image · Matplotlib

### [CS759 — High Performance Computing](cs759)

C++ on Slurm, then OpenMP, then CUDA: scan, matrix multiply, convolution, mergesort, n-body, stencil, and reduction.

The course project is [Rydberg sensor simulation and adaptive search](cs759/project). It connects openEMS evaluations to a Gaussian-process / qLogNEI search. The local Docker two-worker loop is implemented; the README records where that paired run and the older fifteen-point table disagree.

C++ · OpenMP · CUDA · Python · Docker · Slurm

### [CS764 — Topics in Database Management Systems](cs764)

An iterator query engine in C++. Stable internal and external merge sort, filter, aggregation, eight merge-join variants, and set operations, plus Queries 1–6.

C++11 · GNU Make

---

## Skills map

| | |
| --- | --- |
| **Systems** | C, xv6, POSIX threads, virtual memory, a small container runtime |
| **Data systems** | Docker, gRPC, HDFS, Parquet / Arrow, Spark, Hive, Cassandra, Kafka, BigQuery |
| **Graphics** | Canvas, SVG, transforms, Bézier curves, three.js, textures, shaders |
| **Vision** | Edges and Hough, RANSAC homography, panorama blend, depth from focus, optical flow, tracking, landmark reliability for VIO |
| **HPC** | OpenMP, CUDA kernels, shared memory, tiled matmul, Slurm, Gaussian-process search over openEMS |
| **Databases** | Iterator model, external merge sort, merge join, aggregation |
| **Tooling** | Docker Compose, GNU Make, git subtree |

---

## Layout

```
cs537/          # OS environment + projects/p1–p7
cs544/          # p1–p8
cs559/          # workbook1–7, inclass-activity/activity1–7
cs566/          # hw1–hw5
cs566/project/  # GrassVIO
cs759/          # HW01–HW07
cs759/project/  # Rydberg sensor search
cs764/project/  # query engine
scripts/        # uw-bootstrap.sh, uw-push.sh, uw-pull.sh
subtree-remotes.json
```

### Subtree

Needs [jq](https://jqlang.org/). Remotes are listed in `subtree-remotes.json`. The `cs566` homework prefix is marked local and stays in this repo. `cs566/project` and `cs759/project` are separate subtrees. `cs544` is in this repo and is not an entry in that file.

`uw-push.sh` and `uw-pull.sh` read the current directory’s prefix, so run them from the subtree folder.

```bash
./scripts/uw-bootstrap.sh
cd cs759/project && ../../scripts/uw-push.sh
cd cs537/projects/p1 && ../../../scripts/uw-pull.sh
```
