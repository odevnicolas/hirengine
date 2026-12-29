# ps5-payload-sdk for the service, pinned as in PS5 Themes' own Dockerfile (by Blaze414). A commit, not a release:
# its start-up code knows firmware up to 14.42, and on one it doesn't know a payload ends before main().
FROM ubuntu:24.04@sha256:68ee22004a9109b44973313b02ff7b1de250f1de0f5ecb628d73f579aaff33ac
ARG SDK_COMMIT=dfcd88c5b30c6afd60a8ee771e46fef23e6a6aa0
ARG SDK_SHA256=f7c0c8f221c4634355576b4e12d83bda072df0f0614e77147828bc43c6cb1955
ARG LLVM_VERSION=1:18.1.3-1ubuntu1
RUN apt-get update \
 && apt-get install -y --no-install-recommends bash ca-certificates clang-18=${LLVM_VERSION} lld-18=${LLVM_VERSION} \
      llvm-18=${LLVM_VERSION} make python3 wget gcc libc6-dev \
 && rm -rf /var/lib/apt/lists/*
RUN wget -q -O /tmp/sdk.tar.gz https://github.com/ps5-payload-dev/sdk/archive/${SDK_COMMIT}.tar.gz \
 && echo "${SDK_SHA256}  /tmp/sdk.tar.gz" | sha256sum -c - \
 && mkdir /tmp/sdk && tar -xzf /tmp/sdk.tar.gz -C /tmp/sdk --strip-components=1 \
 && make -C /tmp/sdk DESTDIR=/opt/ps5-payload-sdk install && rm -r /tmp/sdk /tmp/sdk.tar.gz
ENV PS5_PAYLOAD_SDK=/opt/ps5-payload-sdk
