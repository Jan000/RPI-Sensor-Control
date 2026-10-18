# Entwicklungsumgebung (amd64, schnell): Build + Unit-Tests mit Mock-HAL.
FROM debian:trixie-slim
COPY docker/build-deps.txt /tmp/build-deps.txt
RUN apt-get update \
 && grep -v '^#' /tmp/build-deps.txt | xargs apt-get install -y --no-install-recommends \
    clang-format clang-tidy git ca-certificates curl iproute2 \
 && rm -rf /var/lib/apt/lists/*
WORKDIR /src
