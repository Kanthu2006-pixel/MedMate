# MedMate C Backend — Linux Container Build
# Compiles the genuine C DSA engine, vendored SQLite 3.55.0, POSIX HTTP server,
# and OpenSSL PBKDF2-HMAC-SHA256 authentication.

FROM debian:bookworm-slim AS builder

RUN apt-get update && apt-get install -y --no-install-recommends \
        gcc \
        make \
        libc6-dev \
        libssl-dev \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /app
COPY backend/ ./backend/
COPY tests/ ./tests/

WORKDIR /app/backend
RUN make clean && make all && make test

FROM debian:bookworm-slim AS runtime

RUN apt-get update && apt-get install -y --no-install-recommends \
        libssl3 \
        ca-certificates \
    && rm -rf /var/lib/apt/lists/* \
    && mkdir -p /data

WORKDIR /app
COPY --from=builder /app/backend/build/medmate /app/medmate

ENV MEDMATE_HOST=0.0.0.0
ENV PORT=8080
ENV MEDMATE_DB_PATH=/data/medmate.db

EXPOSE 8080
VOLUME ["/data"]

CMD ["/app/medmate", "--server"]
