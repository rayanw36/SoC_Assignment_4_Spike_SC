# ==================================================================
# COE661 Assignment 4 - Spike ISS + SystemC co-simulation
#
#   docker build -t soc-a4 .        (1-2 hours; the LAST step runs all tasks,
#                                    so a successful build = results reproduced)
#   docker run --rm soc-a4 cat out/summary.txt
#   docker run --rm -v "${PWD}/out:/host" soc-a4 cp -r out/. /host/   (get plots/CSVs)
#
# Give Docker >= 8 GB RAM and ~30 GB disk.
# ==================================================================
FROM ubuntu:24.04
ENV DEBIAN_FRONTEND=noninteractive
ARG JOBS=4

RUN apt-get update && apt-get install -y \
    autoconf automake autotools-dev curl wget python3 python3-pip python3-tomli \
    python3-numpy python3-matplotlib \
    libmpc-dev libmpfr-dev libgmp-dev gawk build-essential bison flex texinfo \
    gperf libtool patchutils bc zlib1g-dev libexpat-dev ninja-build git cmake \
    libglib2.0-dev libslirp-dev device-tree-compiler \
    libboost-regex-dev libboost-system-dev \
    && rm -rf /var/lib/apt/lists/*

ENV RISCV=/opt/riscv
ENV PATH=$RISCV/bin:$PATH
WORKDIR /opt

# ---- 1. RISC-V GNU bare-metal toolchain (GCC 16.1.0) ----------------------
# Pinned to the repository state used for the reported results
# (toolchain built 2026-10-27 ~10:20 +0300). The exact GCC version matters:
# it compiles pk and the test programs, so it determines the instruction counts.
RUN git clone --filter=blob:none https://github.com/riscv-collab/riscv-gnu-toolchain && \
    cd riscv-gnu-toolchain && \
    git checkout "$(git rev-list -n 1 --before='2026-10-27 09:45:00 +0300' HEAD)" && \
    git rev-parse HEAD > /opt/TOOLCHAIN_COMMIT && \
    (git submodule update --init --depth 1 binutils gcc newlib || \
     git submodule update --init binutils gcc newlib) && \
    ./configure --prefix=$RISCV --enable-multilib --disable-gdb && \
    make -j${JOBS} && \
    cd /opt && rm -rf riscv-gnu-toolchain && \
    riscv64-unknown-elf-gcc --version | head -1

# ---- 2. Spike at the pinned commit + our two patches ---------------------
COPY patches /repo/patches
RUN git init riscv-isa-sim && cd riscv-isa-sim && \
    git remote add origin https://github.com/riscv-software-src/riscv-isa-sim && \
    git fetch --depth 1 origin f2207b5a7dc83a4695b019b8e95080de047a81cc && \
    git checkout FETCH_HEAD && \
    git submodule update --init --recursive --depth 1 && \
    git apply /repo/patches/spike_single_step.patch && \
    git apply /repo/patches/spike_cache_miss_hook.patch && \
    mkdir build && cd build && ../configure --prefix=$RISCV && \
    make -j${JOBS} && make install && \
    cd /opt/riscv-isa-sim && rm -rf build

# ---- 3. Proxy kernel (pk) at the pinned commit ----------------------------
RUN git init riscv-pk && cd riscv-pk && \
    git remote add origin https://github.com/riscv-software-src/riscv-pk && \
    git fetch --depth 1 origin 9c61d29846d8521d9487a57739330f9682d5b542 && \
    git checkout FETCH_HEAD && \
    mkdir build && cd build && \
    ../configure --prefix=$RISCV --host=riscv64-unknown-elf && \
    make -j${JOBS} && make install && \
    cd /opt && rm -rf riscv-pk

# ---- 4. SystemC 2.3.3 built as C++20 (must match Spike's C++20) -----------
RUN (wget -q https://www.accellera.org/images/downloads/standards/systemc/systemc-2.3.3.tar.gz \
     || wget -q -O systemc-2.3.3.tar.gz \
        https://github.com/accellera-official/systemc/archive/refs/tags/2.3.3.tar.gz) && \
    tar xzf systemc-2.3.3.tar.gz && rm systemc-2.3.3.tar.gz && \
    cd systemc-2.3.3 && mkdir build && cd build && \
    ../configure --prefix=/opt/systemc-cxx20 CXXFLAGS="-std=c++20" && \
    make -j${JOBS} && make install && \
    cd /opt && rm -rf systemc-2.3.3

# ---- 5. Dhrystone source (riscv-tests, pinned) - optional extra -----------
RUN git init riscv-tests && cd riscv-tests && \
    git remote add origin https://github.com/riscv-software-src/riscv-tests && \
    git fetch --depth 1 origin 1b3f8bd665d79e5985753a558dae4e3718e2edc8 && \
    git checkout FETCH_HEAD

# ---- 6. Our code, then run every task (build fails if anything breaks) ----
COPY . /repo
WORKDIR /repo
RUN bash run_all.sh

CMD ["bash"]
