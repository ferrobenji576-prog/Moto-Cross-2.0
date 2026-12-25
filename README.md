# Moto PS2 (demo propia)

- `main.c`: juego con 30 niveles generados por semilla (cada nivel siempre igual), fondos y suelos de color distintos por nivel, ruedas con rayos que giran, suspensión y humo de escape.
- `assets/moto.png`: sprite de la moto, SIN ruedas. Reemplazalo por tu propio dibujo.
- `Makefile`: compila con ps2sdk.
- `.github/workflows/build.yml`: compila en la nube.

## Antes de compilar
1. Ajustá `REAR_AX`, `FRONT_AX`, `AXLE_Y`, `SPR_W` y `SPR_H` según tu PNG.
2. Cargá el PNG en `main()` con `gsKit_texture_png` y dibujalo con `gsKit_prim_sprite_texture`.
3. En PCSX2 el PNG se lee desde `host0:`. En hardware real ponelo en la memory card o en el disco.

## Estado
Código escrito sin compilar ni probar en PCSX2. Si hay errores de firmas de gsKit, corregilos según tu versión del SDK.

## Niveles
- 30 niveles, cada uno con terreno, rampas móviles, pinchos y colores propios (parámetros en `params_for`).
- Pinchos: si una rueda toca la punta, se reinicia el nivel.
- Rampas móviles: suben y bajan con el tiempo; el suelo las toma como parte del terreno.
