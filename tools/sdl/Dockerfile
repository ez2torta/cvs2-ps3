# Imagen para compilar y probar el frontend SDL2 de PC (con Xvfb para capturas sin pantalla).
FROM debian:trixie-slim
RUN apt-get update && apt-get install -y --no-install-recommends gcc libc6-dev libsdl2-dev xvfb xauth xdotool imagemagick ca-certificates \
    && rm -rf /var/lib/apt/lists/*
