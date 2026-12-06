# Don - Key Drums: estado y próximos pasos

Última actualización: 2026-12-02

## Hecho
- Fase 1 completa: motor SFZ propio (`source/engine`): parser con #define/#include y extensiones ARIA, streaming con caché LRU, round robin, capas de velocidad, choke (off_by y aftertouch), polifonía, filtros y fades contra clics.
- Plugin VST3 + Standalone con UI provisional (`source/plugin`). En Mac se instala solo en `~/Library/Audio/Plug-Ins/VST3`. Probado en Morning DAW: funciona.
- `dkd-test` (`tools/dkd-test`): kit sintético y pruebas de render. Pasan las 27 con el kit sintético y todas con el Muldjord real.
- pluginval 1.0.4 en Mac, nivel 10: SUCCESS.
- Muldjord Kit instalado en `~/Library/Application Support/Don - Key Drums/Kits/MuldjordKit` (con `donkey-kit.json`).
- Linux: colima instalado (`colima start --vm-type vz --vz-rosetta --cpu 6 --memory 8 --disk 40`) y `tools/linux/build-linux.sh` (Docker, Ubuntu 22.04, x86_64). Salida en `dist/linux-x86_64/`.

## En curso al parar
- Fase 2 (batería dibujada): hecha.
- UI nueva al estilo consola, con diseño propio y la marca Don - Key, sin logos ni fotos ajenas (`source/ui/MainPanel`, `Theme`, `KitView`):
  - Barra superior: logo, selector de kit con flechas y menú (abrir SFZ, reescanear, carpeta), y perilla master con medidores L/R.
  - Escenario: batería vista desde arriba sobre parquet en espiga, con brillo según la velocidad y clic con velocidad.
  - 8 canales: medidor LED, volumen, pan, M y S.
  - Barra de estado: round robin, capas de velocidad, MIDI, CPU y voces.
  - El diseño se dibuja en un espacio de 1200x780 y se escala.
- Motor: bus de 8 canales con ganancia en rampa, pan, mute/solo y picos (`DrumEngine::setChannel/takeChannelPeak/takeMasterPeak`).
  - Las regiones se asignan a un canal con el bloque `channels` de `donkey-kit.json` (regex sobre el nombre de la muestra) o, si no hay, por nota GM.
  - Manifiesto del Muldjord en `packs/muldjord/donkey-kit.json`, copiado a la carpeta del kit instalado.
- Parámetros del host: `master` y `chN_vol/pan/mute/solo` (N = 1..8).
- Pruebas: dkd-test pasa todas con el kit sintético, incluidas 3 nuevas del mezclador. pluginval en Mac, nivel 10: SUCCESS.
  - Nota: con `--quick`, el Muldjord marca 5 "posibles clics" (3,06 s, 3,18 s, 6,30 s, 12,96 s y 13,33 s). Ya salían antes de este cambio; falta revisarlos.
- `dkd-snapshot` genera capturas: `build/dkd-snapshot_artefacts/Release/dkd-snapshot test-renders/ui <kit.sfz> 1200`.

## Hecho en la sesión del 2026-12-02 (tarde)
- Notas nuevas en Muldjord vía `donkey-kit.json` ("aliases" e "include"): Re 50 = tom agudo (+300 cents), Mi 40 = caja aguda (+250), Sol 43 = tom de piso grave (-250), Mib 39 = golpe de aro del redoblante (copia del side stick 37). Las baquetas sintetizadas (`tools/sounds/make_sticks.py`, `packs/common/sticks`) quedaron sin usar, porque el usuario quería el aro.
- Ritmos: `tools/grooves/make_grooves.py` genera 96 MIDI originales (CC0) en `resources/grooves`. Son 12 géneros con Intro, Verse A, Verse B, Chorus, Fill 1-3 y Ending, y van embebidos con juce_add_binary_data.
- `source/grooves/GroovePlayer`: sigue al host si está en reproducción y, si no, usa un reloj interno. Las partes cambian en el siguiente compás, el fill vuelve al loop, la intro pasa al Verse A y el final se detiene. Se prueba con dkd-snapshot (`groove-player.wav`).
- Reverb: envío post-fader por canal (`chN_rev`), `rev_size` y `rev_return` (Freeverb de JUCE). Tiene prueba en dkd-test.
- Identidad igual a Don-Key GM y Strings: COMPANY_NAME "Don-Key", código de fabricante Mjsy y BUNDLE_ID com.mj.donkeydrums. Al cambiar el ID, el plugin aparece como uno nuevo en el DAW.
- Créditos en `resources/CREDITS.txt` y logo del burrito en `resources/branding/don-key-icon-256.png`, los dos embebidos.

## UI nueva: HECHA (2026-12-02)
- Kit en vista 3/4 con soportes, micrófonos, platillos martillados y contornos cian.
- Escenario con esquinas redondeadas y paneles laterales de madera.
- Barra superior: logo del burrito, "by Manuel Camargo", ⓘ (Acerca de con CREDITS.txt), selector de kit, REVERB/SIZE, MASTER y PEAK.
- Pestañas MIXER (8 canales con PAN, REV, M y S) y GROOVES (12 géneros, 8 partes, PLAY/STOP, BPM y arrastre al DAW).
- Capturas con `dkd-snapshot` (incluye `ui-grooves.png`). pluginval en Mac: SUCCESS.
- Al cambiar el fabricante a "Don-Key" (código Mjsy), Morning DAW lo ve como un VST nuevo; el usuario lo quiere así.

## SIGUIENTE
1. Probar en Morning DAW: ritmos sincronizados con el transporte, arrastre de MIDI al DAW y reverb.
2. Si el ritmo suena con otro género, el panel GROOVES podría seguirlo; ahora solo muestra el género seleccionado.
3. Publicar el repositorio en github.com/manueljcamargop/Don-Key-Drums, que ya citan los créditos.
4. Fase 5: packs e instaladores (incluido Gogodze). Fase 7: firma y notarización, y build universal.
5. Posibles clics del Muldjord en `--quick`, por revisar.

## Pendiente (plan aprobado)
3. Mezclador HECHO. Falta: mapa GM remapeable (en Muldjord las notas 39, 43 y 50 no están mapeadas), revisar los posibles clics del Muldjord y probar la UI nueva en Morning DAW.
4. Grooves (Groove MIDI Dataset con remapeo Roland → GM, más grooves originales en 6/8, jazz y side stick).
5. Packs e instaladores (Gogodze Phu Vol II con UNA sola mezcla, CC0).
6. Créditos y licencias: THIRD_PARTY_NOTICES, `licenses/`, "Acerca de" y README.
7. Pruebas en DAW de Linux; firma y notarización en Mac (necesita el Developer ID del usuario); build universal arm64 + x86_64.
