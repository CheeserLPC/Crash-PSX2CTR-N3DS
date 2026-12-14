FROM devkitpro/devkitarm:latest

ENV DEBIAN_FRONTEND=noninteractive
ENV DEVKITPRO=/opt/devkitpro
ENV PATH="/opt/devkitpro/tools/bin:/opt/devkitpro/devkitARM/bin:${PATH}"

RUN apt-get update && apt-get install -y --no-install-recommends \
    python3 \
    ca-certificates \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /work
ENTRYPOINT ["python3", "build.py"]
