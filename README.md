# c-docker: A Mini-Docker Implementation in C

This project is a minimal container runtime built from scratch in C for an Operating Systems course (Phase 2). It demonstrates the core principles of containerization using fundamental Linux kernel features, similar to how Docker's `runc` works.

It successfully implements the three pillars of containerization:
1.  **Isolation:** Using Linux **Namespaces** (PID, Mount, UTS) and `pivot_root` for a secure filesystem jail.
2.  **Resource Limiting:** Using **Cgroups v1** to control Memory and CPU usage.
3.  **Layered Filesystems:** Using **OverlayFS** for copy-on-write functionality, mimicking Docker images.

## Prerequisites

* **Operating System:** Linux (Developed and tested on Ubuntu 20.04 with Kernel 5.15). Requires kernel support for Namespaces, Cgroups v1, and OverlayFS.
* **Build Tools:** `gcc` (version 9+ recommended), `make`.
* **Other Tools:** `wget`, `tar`.

You can check your build tools with:
```bash
gcc --version
make --version
wget --version

Setup (After Cloning)

The base container image (Alpine Linux Mini Rootfs) is not included in this repository (due to .gitignore). You need to download it after cloning:
Bash

# Navigate to the project directory after cloning
cd c-docker

# Create directories for images and containers
mkdir -p images/alpine
mkdir containers

# Download and unpack the Alpine image
echo "Downloading Alpine rootfs..."
wget -q --show-progress -O alpine.tar.gz [https://dl-cdn.alpinelinux.org/alpine/v3.19/releases/x86_64/alpine-minirootfs-3.19.1-x86_64.tar.gz](https://dl-cdn.alpinelinux.org/alpine/v3.19/releases/x86_64/alpine-minirootfs-3.19.1-x86_64.tar.gz)
echo "Unpacking rootfs..."
tar -xzvf alpine.tar.gz -C ./images/alpine > /dev/null
rm alpine.tar.gz

echo "Setup complete. Alpine rootfs is ready in ./images/alpine"

Building

The project uses a simple Makefile. To compile:
Bash

make clean  # Optional: remove previous build files
make

This will create the c-docker executable in the project root.

Running

The program requires sudo privileges to manipulate namespaces, Cgroups, and mounts.

Basic Syntax:
Bash

sudo ./c-docker run [OPTIONS] <command> [args...]

Available Options:

    --mem <bytes>: Sets the memory limit (RAM + Swap) in bytes. Uses Cgroup v1 memory.limit_in_bytes and memory.memsw.limit_in_bytes.

        Example: --mem 52428800 (for 50MB)

    --cpu-quota <value>: Sets the CPU quota. Uses Cgroup v1 cpu.cfs_quota_us within the cpu,cpuacct controller. Value is microseconds per 100,000us period.

        Example: --cpu-quota 10000 (for 10% of one CPU core)

    --overlay: Enables the OverlayFS copy-on-write filesystem. If omitted, a simple bind mount is used.

Example Commands:
Bash

# Run a basic shell
sudo ./c-docker run /bin/sh

# Run a shell with a 100MB memory limit
sudo ./c-docker run --mem 104857600 /bin/sh
sudo ./c-docker run --mem 10485760 /bin/sh/ #10mb
sudo ./c-docker run --mem 209715200 /bin/sh #20mb

# Run a shell using OverlayFS
sudo ./c-docker run --overlay /bin/sh

# Run a specific command inside the container
sudo ./c-docker run --mem 52428800 --overlay /bin/echo "Hello from container!"

Testing & Demonstration

Here are three tests to demonstrate the core features:

Test 1: Isolation (Namespaces & pivot_root)

This test proves the container has its own PID tree, hostname, and filesystem root.
Bash

sudo ./c-docker run /bin/sh

Inside the / # prompt:
Bash

# 1. Check PID Namespace (sh should be PID 1)
ps aux

# 2. Check UTS Namespace (hostname should be c-docker-01)
hostname

# 3. Check Mount Namespace (should see Alpine rootfs)
ls /

# 4. Prove filesystem isolation (cannot see host files)
ls /home

# 5. Exit
exit

Expected Output: ps aux shows /bin/sh as PID 1. hostname shows c-docker-01. ls / shows Alpine files. ls /home is empty.

Test 2: Resource Limits (Cgroups)

This test proves the memory limit is enforced by the kernel's OOM Killer.
Bash

# Run with a 50MB memory limit
sudo ./c-docker run --mem 52428800 /bin/sh

Inside the / # prompt, attempt to use more memory than the limit:
Bash

# Try to allocate a 75MB buffer
dd if=/dev/zero of=/dev/null bs=75M count=1

Expected Output: The command prints Killed, and the container immediately exits. This confirms the Cgroup limit (set via memory.limit_in_bytes and memory.memsw.limit_in_bytes) was enforced.

Test 3: OverlayFS (Copy-on-Write)

This test proves the layered filesystem works.
Bash

# Run with the --overlay flag
sudo ./c-docker run --overlay /bin/sh

Inside the / # prompt:
Bash

# Create a file in the container's root
touch /my_overlay_test.txt

# Verify the file exists inside the container
ls /

# Exit
exit

Back in your host terminal:
Bash

# Find the container's PID from the previous command's output
# (e.g., "Spawned container with PID: 12345")
# The container directory is always '1' due to PID namespacing (see explanation below)

# 1. Check the 'upper' directory (writable layer) - File should be here
ls ./containers/1/upper/

# 2. Check the base image directory (read-only layer) - File should NOT be here
ls ./images/alpine/

Expected Output: my_overlay_test.txt appears only in the ./containers/1/upper/ directory.

Important Note on ./containers/1 Directory: The container's writable files are always stored in ./containers/1/upper/, regardless of the host PID. This is because the child process uses getpid() to determine the directory name after entering the new PID namespace, where it is always PID 1. This behavior is a direct demonstration of PID namespace isolation.

Core OS Concepts Implemented

    Namespaces (clone() syscall): PID, Mount (MNT), UTS isolation.

    Control Groups (Cgroups v1): Memory (memory.limit_in_bytes, memory.memsw.limit_in_bytes) and CPU (cpu.cfs_quota_us in cpu,cpuacct) limits via /sys/fs/cgroup manipulation.

    Filesystem Management:

        pivot_root syscall for secure root filesystem change.

        mount syscall for virtual filesystems (procfs, devtmpfs) and OverlayFS.

        OverlayFS union filesystem (lowerdir, upperdir, workdir).

    Inter-Process Communication (IPC): pipe() used for synchronization between parent (main.c) and child (process.c) to prevent Cgroup race conditions.
