# Mattle

Mattle lets you use [Rattle](https://github.com/anthropics/rattle), Anthropic's verified, Rust-like systems language, on an Apple Silicon (M-series) Mac.

Rattle only supports x86-64 Linux. Its compiler is written in Rattle and builds static x86-64 Linux executables, and its proofs assume an x86-64-v3 processor and a Linux kernel. Mattle doesn't change Rattle. It runs the unchanged toolchain in an x86-64 Linux container on your Mac, and the `mattle` command drives it from macOS:

```sh
./mattle doctor                         # check your setup
./mattle rattle build --unproved ...    # run the compiler on files in the current folder
./mattle run build/app                  # run what it built
```

> [!IMPORTANT]
> Programs that Rattle builds are x86-64 Linux executables. They run inside Mattle's container, not as native macOS apps. And when they run under emulation, Rattle's theorems don't cover them, because the theorems assume a real x86 processor and a real Linux kernel. Use Mattle to develop and check programs, and run them on x86-64 Linux when the guarantees matter. See [Caveats](#caveats).

## What you need

- An Apple Silicon Mac. With 16 GB you can build programs; bootstrapping the compiler yourself needs a container VM with 32 GiB, so a Mac with 48 GB or more.
- About 150 GB of free disk for the Rattle checkout, its build and Bazel's cache.
- A container runtime: [Colima](https://github.com/abiosoft/colima) (free and open source, used below), [OrbStack](https://orbstack.dev) or [Docker Desktop](https://www.docker.com/products/docker-desktop/).

### Why not Rosetta?

Rattle needs x86-64-v3 instructions: AVX2, FMA, BMI1/2, LZCNT, MOVBE and F16C. macOS's Rosetta can run some of them for Mac apps, but [reports say](https://github.com/orbstack/orbstack/issues/530) Rosetta for Linux VMs doesn't expose AVX2, BMI or F16C. Under Rosetta, Rattle would crash with "illegal instruction". So Mattle uses QEMU's emulation, which runs all of x86-64-v3 but is slower. `./mattle doctor` runs [a probe](probe/x86-64-v3-probe.c) that executes each of these instructions and tells you if your runtime can't.

## Setup

### 1. Start a container runtime without Rosetta

**Colima:**

```sh
brew install colima docker
colima start --arch aarch64 --vm-type vz --cpu 8 --memory 24 --disk 200
docker run --privileged --rm tonistiigi/binfmt --install amd64   # register QEMU for x86-64
```

Don't pass `--vz-rosetta`. Use `--memory 32` or more if you will bootstrap. Run the `binfmt` line again after each `colima restart`.

**OrbStack:** Settings → System → turn off *Use Rosetta to run Intel code*, set the memory limit, and restart OrbStack.

**Docker Desktop:** Settings → General → turn off *Use Rosetta for x86_64/amd64 emulation on Apple Silicon*. Then Settings → Resources → set the memory, and restart.

### 2. Build the image and check it

```sh
git clone https://github.com/dennismysh/Mattle && cd Mattle
./mattle setup     # builds the x86-64 Ubuntu image with Bazelisk, rustup and gcc
./mattle doctor    # checks memory and runs the x86-64-v3 probe
```

### 3. Fetch Rattle

```sh
./mattle fetch            # clones anthropics/rattle into a Docker volume
./mattle fetch <commit>   # or pins a commit or tag
```

The checkout lives in the `mattle-src` volume and the caches live in `mattle-cache`. They survive between runs, and `./mattle clean` deletes them.

### 4. Get a compiler

Rattle has to be bootstrapped from source. Natively this takes 4–6 hours on 12 cores with 32 GiB, and under QEMU it is several times slower: expect a day or more on a Mac. Choose one way:

**A. Bootstrap on an x86-64 Linux machine, then import it (recommended).** Any x86-64-v3 Linux box or cloud VM with Docker works, such as an AWS `c7i.4xlarge` or similar. The same image runs there natively:

```sh
# on the Linux machine
git clone https://github.com/dennismysh/Mattle && cd Mattle
./mattle setup && ./mattle fetch <commit> && ./mattle bootstrap
./mattle export rattle-<commit>.tar.gz

# on your Mac, with the same commit fetched
./mattle import rattle-<commit>.tar.gz
```

The archive records which Rattle commit built it, and `import` refuses it if your checkout is at a different commit. That matters because the compiler and the standard library must match. `import` also takes an `https://` URL.

**B. Bootstrap on the Mac.** Give the VM at least 32 GiB, then run `./mattle bootstrap` and leave it overnight. It can be silent for hours.

### 5. Use it

The current folder is mounted at `/work` in the container, so relative paths work. For example, from your project folder:

```sh
# Build Rattle's standard library once, through Bazel in Rattle's own workspace
./mattle bazel build --output_groups=code //library/{core,os,access,heap,global,alloc,std}

# Then compile and run a program without proofs (see Rattle's README for the flags)
./mattle shell
cd $RATTLE_ROOT/rattle
build/rattle build --unproved --crate-name bank --output build/bank \
    --library-crates core,os,access,heap,global,alloc,std \
    $(for c in core os access heap global alloc std; do echo $c=bazel-bin/library/$c/$c.rti; done) \
    bank=tests/first_programs/bank/src/main.rt,core,std
build/bank
```

To prove a program and run it, use Rattle's Bazel rules:

```sh
echo hello | ./mattle bazel run //tests/programs/cat
./mattle bazel test //tests/runner/stack:stack_test
```

Then read [Rattle's guide](https://github.com/anthropics/rattle/blob/main/rattle/docs/GUIDE.md).

## Commands

| Command | What it does |
|---|---|
| `doctor` | Checks the runtime, its memory, and that it runs x86-64-v3 code |
| `setup` | Builds the container image |
| `fetch [REF]` | Clones Rattle, or updates it to a commit or tag |
| `bootstrap [ARGS]` | Runs Rattle's `./bootstrap.sh`; with `build/rattle` it rebuilds from your compiler in about 45 minutes (natively) |
| `import FILE\|URL`, `export FILE` | Moves a bootstrapped compiler between machines |
| `rattle ARGS` | Runs the compiler in `/work` (the current folder) |
| `bazel ARGS` | Runs Bazel in Rattle's workspace |
| `run FILE [ARGS]` | Runs an x86-64 Linux executable from the current folder |
| `exec CMD`, `shell` | Runs a command, or a shell, in the container |
| `status`, `clean` | Shows the Rattle commit and compiler, or deletes the volumes |

Settings come from environment variables:

| Variable | Default | Use |
|---|---|---|
| `MATTLE_DOCKER` | `docker` | Set to `podman` to use Podman |
| `MATTLE_IMAGE` | `mattle:latest` | The image's name |
| `MATTLE_DOCKER_FLAGS` | | Extra flags for `docker run`, such as `--memory 30g` or `--cpus 8` |
| `MATTLE_BUILD_FLAGS` | | Extra flags for `docker build` |
| `MATTLE_CA_CERT` | | A PEM file with an extra CA, for networks with an HTTPS-intercepting proxy |
| `MATTLE_SRC_VOLUME`, `MATTLE_CACHE_VOLUME` | `mattle-src`, `mattle-cache` | The volumes' names |
| `MATTLE_RATTLE_URL` | `https://github.com/anthropics/rattle.git` | Where `fetch` clones from |

## Caveats

- **Proofs still check, but the guarantees are about real hardware.** The compiler is unchanged, so a proof that checks under Mattle is the same proof that checks on Linux, and the compiler should emit the same bytes. But Rattle's [threat model](https://github.com/anthropics/rattle/blob/main/rattle/docs/THREAT_MODEL.md) assumes an x86-64-v3 processor and a Linux kernel that behave as intended. Under QEMU, the processor is QEMU's translator and the kernel is the VM's ARM64 Linux, reached through QEMU's system call translation. Neither one is modeled, so nothing is proved about a program running there.
- **Speed.** Expect compiles and Bazel runs to be several times slower than on native x86-64 hardware.
- **AVX-512.** Builds with `--processor x86-64-v4+...` need AVX-512, which QEMU's user-mode emulation may not provide. Run those binaries on an AVX-512 machine.
- **Bazel's sandbox.** Containers run with `seccomp=unconfined` so that Bazel's Linux sandbox can create namespaces. If it still fails, put `build --spawn_strategy=processwrapper-sandbox` in Rattle's `user.bazelrc` (inside `./mattle shell`).
- **Linux hosts.** `mattle` also works on x86-64 Linux, natively. The container's user is uid 1000, so on a Linux host whose uid is different, files written to `/work` belong to uid 1000.

## Troubleshooting

| Symptom | Cause and fix |
|---|---|
| `Illegal instruction`, or the probe says MISSING | Rosetta is running x86 code. Turn it off (step 1) and run `./mattle doctor` again |
| `exec format error` | No x86-64 emulator is registered. On Colima, run the `binfmt` line from step 1 again |
| Exit code 137, or `Killed` | Out of memory. Give the VM more (32 GiB to bootstrap) |
| `certificate verify failed` during `setup` | Your network intercepts HTTPS. Run `MATTLE_CA_CERT=/path/to/ca.pem ./mattle setup` |
| `No compiler yet` | Run `./mattle bootstrap` or `./mattle import` (step 4) |

## Why there is no native port

A native Apple Silicon port would mean Rattle compiling to AArch64 Mach-O executables that run directly on macOS. In Rattle's design that isn't a matter of porting code:

- **A new verified backend.** The backend is about 2.3 million lines, mostly x86-64 code generators and their proofs. All of them prove that the generated code refines MIR against a formal x86 model. AArch64 needs its own instruction encoder and code generators, with new proofs.
- **A new machine model.** Rattle's theorems end at a formal model of x86-TSO processors and Linux processes. Arm's memory model is weaker than TSO, so the concurrency proofs and the compiler's mappings of atomics would have to be redone against a formal Arm model.
- **A new OS model.** Rattle's programs make Linux system calls directly and link no libc. macOS has no stable system call interface, so programs must call `libSystem`, which Rattle would have to model or treat as trusted foreign code. It also needs a Mach-O writer and code signing.
- **The bootstrap.** The compiler compiles itself, so a native compiler needs a backend that can compile the whole compiler first.

Rattle's README lists "more targets" as an open research question. Mattle is the practical route until that changes.

## Rattle's license

Rattle isn't included in this repository: `mattle fetch` downloads it from its official repository. It is under the Apache License 2.0, and it is a research preview that Anthropic doesn't maintain.
