# For test.sh: a compiler with its checks, and the real Mono, which the console's home screen runs on.
FROM ubuntu:24.04
RUN apt-get update && apt-get install -y --no-install-recommends clang-18 libclang-rt-18-dev llvm-18 lld-18 libc6-dev g++ python3 python3-pil && rm -rf /var/lib/apt/lists/*
RUN apt-get update && apt-get install -y --no-install-recommends libmonosgen-2.0-dev mono-mcs && rm -rf /var/lib/apt/lists/*
