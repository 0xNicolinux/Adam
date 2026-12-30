# Onde a versão de Linux da Adam é compilada: com a glibc do Ubuntu 24.04, o executável abre nele e em tudo
# o que for mais novo. O Clang de lá é velho demais para o código; o do apt.llvm.org serve.
FROM ubuntu:24.04
RUN apt-get update && apt-get install -y --no-install-recommends ca-certificates curl && \
  curl -fsSL https://apt.llvm.org/llvm-snapshot.gpg.key -o /etc/apt/trusted.gpg.d/llvm.asc && \
  echo "deb https://apt.llvm.org/noble/ llvm-toolchain-noble-21 main" > /etc/apt/sources.list.d/llvm.list && \
  apt-get update && apt-get install -y --no-install-recommends \
    clang-21 lld-21 g++-14 cmake ninja-build python3 pkg-config git \
    libwayland-dev wayland-protocols libxkbcommon-dev libegl-dev libdecor-0-dev libx11-dev libxext-dev \
    libxrandr-dev libxcursor-dev libxi-dev libxss-dev libxtst-dev libxfixes-dev \
    libdbus-1-dev libudev-dev libusb-1.0-0-dev && \
  ln -s clang-21 /usr/bin/clang && ln -s clang++-21 /usr/bin/clang++ && rm -rf /var/lib/apt/lists/*
