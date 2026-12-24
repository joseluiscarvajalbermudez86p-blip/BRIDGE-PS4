# Compilar
**Desde el teléfono:** cada cambio en `main` se compila en GitHub Actions y publica el PKG en Releases.

**En Linux:** clang-18, lld-18, OpenOrbis v0.5.4 (`toolchain-llvm-18.tar.gz`) y OpenSSL 1.1 para PkgTool.

    export OO_PS4_TOOLCHAIN=/ruta/OpenOrbis/PS4Toolchain
    make test   # pruebas del servidor en PC (g++ y python3; usa el puerto 8080)
    make        # genera el PKG
