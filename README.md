# CONTRAATAQUE (PS2)

Shooter en primera persona para PlayStation 2, homenaje a Counter-Strike 1.6.
Escrito en C con **ps2sdk + gsKit**. Los modelos 3D (soldados, mangas, pistolas y cuchillo) se generan a partir de las imágenes de `referencias/`.

## Contenido
- **2 equipos**: Equipo 1 **GUERRILLA** (camuflaje desierto, pasamontañas negro) y Equipo 2 **GIGN** (camuflaje verde, pasamontañas azul, máscara de gas).
- **Armas**: cuchillo, Glock 18, USP .45 con silenciador, Beretta 92, M1911 y Desert Eagle.
- **Partida 4 vs 4** contra bots (3 compañeros + 4 enemigos). Gana el primero en llegar a 8 rondas.
- Rondas de 1:55, tiempo de congelamiento, **menú de compra** con dinero ($800 inicial, +$300 por baja, +$1500 con cuchillo, $3250 al ganar / $1400 al perder), chaleco y casco.
- Tiros a la cabeza x4, cuchillazo por la espalda letal, radar, killfeed, tabla de puntaje y modo espectador al morir.
- Mapa **de_polvo** (arena, cajas, pasillos).

## Controles (DualShock 2)
| Botón | Acción |
|---|---|
| Stick izq. / cruceta | Moverse |
| Stick der. | Mirar |
| R1 o R2 | Disparar |
| L1 | Cambiar cuchillo / pistola (muerto: cambiar a quién mirás) |
| Cuadrado | Recargar |
| X | Saltar (se puede subir a las cajas) |
| Triángulo | Menú de compra (primeros 20 s de la ronda) |
| Select (mantener) | Tabla de puntaje |
| Start | Pausa |

## Cómo compilar con GitHub
1. Subí todos los archivos a un repositorio (incluida la carpeta `.github/workflows/build.yml`).
   Si desde el celular no se sube la carpeta `.github`, creá el archivo a mano con
   *Add file → Create new file*, nombre `.github/workflows/build.yml`, y pegá el contenido.
2. Entrá a la pestaña **Actions**: se compila solo con cada cambio (o tocá *Run workflow*).
3. Cuando termine (tilde verde), abrí la ejecución y descargá **contraataque-ps2**.
   Adentro están `contraataque.elf` y `contraataque.iso`.

## Modelos 3D desde las imágenes
`tools/make_assets.py` lee las imágenes de `referencias/` y genera `assets.h`:
- **Pistolas y cuchillo**: recorta la silueta y la extruye pixel por pixel (estilo voxel).
- **Soldados**: cada parte del cuerpo (cabeza, torso, brazos, piernas, botas) toma los colores de la imagen en pose T.
- **Brazos en primera persona**: los colores de las mangas (con el parche GIGN) salen de las imágenes de brazos.

Si cambiás una imagen, corré en la PC (necesita Python con numpy, scipy y Pillow):
`python3 tools/make_assets.py referencias` y subí el `assets.h` nuevo.

## Personaje importado (.obj)
Los dos equipos usan el modelo `modelos/Human.obj`. `tools/obj2model.py` lo convierte en `player_model.h`:
reduce los triángulos para la PS2 (1100 de cerca, 380 de lejos), pone los brazos apuntando,
lo viste con la ropa de cada equipo (colores de las imágenes de `referencias/`) y prepara las piernas para caminar.
El GIGN además lleva chaleco, máscara de gas y filtro en 3D.

Para cambiar el modelo: `python3 tools/obj2model.py modelos/TuModelo.obj referencias` y subí el `player_model.h` nuevo.
El modelo tiene que estar de pie, mirando hacia +Z, en metros (~1,8 m), en pose T o A.
Para volver a los soldados de cajas: en `models.c` poné `#define USE_CUSTOM_MODEL 0`.

## Archivos
- `main.c` – arranque de la PS2 y bucle principal
- `gfx.c` – motor 3D (cámara, recorte, sombreado, niebla, fuente) sobre gsKit
- `models.c` – arma los modelos 3D con los datos de `assets.h`
- `assets.h` – datos generados desde las imágenes
- `player_model.h` – personaje generado desde el .obj
- `map.c` – mapa, colisiones, disparos contra paredes, caminos de los bots
- `game.c` – jugador, bots, rondas, compra y HUD
- `input.c` – control
