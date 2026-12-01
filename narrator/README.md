# Integrated in Luvarek Studio

Build from the desktop source root with `./build.sh`. The original Narrator 0.3.0 documentation follows for reference; standalone packaging instructions are superseded. Edge TTS is optional and never bundled or installed automatically.

## Long narrations (0.3.4)

Long Edge TTS scripts are automatically split into UTF-8-safe blocks, synthesized and retried independently, then joined with FFmpeg into one cached MP3. The timeline still contains a single segment. Block progress is shown during generation. Edge TTS is optional; FFmpeg and ffprobe are required for long voice generation and export.

## Numbered narration editor (0.3.3)

Open a video, enter the start time (e.g. `00:30`), and paste your text. Click **Save and add another text** to keep it in the numbered table and create a new draft at the current playhead. Enter the next start time and repeat. Select an existing row to edit it; drag its numbered block in the timeline to move it. Generate all voices, enable narrated playback and review the timing before exporting. Save the project as JSON to resume later.

The existing voice engine detection, translation tools and SRT import are retained. Edge TTS is optional.

# Luvarek Video Narrator 0.3.0

Agrega narración por voz sincronizada a grabaciones de pantalla (demos de Essora / Luvarek)
sin micrófono y **sin recomprimir el video**. Escribís el guion en español y la voz puede
hablar en inglés (u otro de los 12 idiomas de Essora), con subtítulos en uno o dos idiomas.
C++20 + Qt6, sin Python en la interfaz.

## Compilar

```bash
# En Essora: detecta /opt/essora/qt6 solo y graba el RPATH
cmake -B build && cmake --build build -j$(nproc)
./build/luvarek-narrator

# Cualquier otra Qt6 (>= 6.2, con qtmultimedia)
cmake -B build -DLUVAREK_QT6_PREFIX=/ruta/a/qt6
# Forzar la Qt6 del sistema aunque exista /opt/essora/qt6
cmake -B build -DLUVAREK_QT6_PREFIX=
```

Paquete `.deb`:

```bash
./build-deb.sh                       # /opt/essora/qt6 si existe, si no la del sistema
QT6_PREFIX=/ruta/qt6 ./build-deb.sh  # otra Qt
QT6_PREFIX= ./build-deb.sh           # Qt del sistema (requiere qt6-base-dev qt6-multimedia-dev)
```

## Motores de voz

| Motor | Tipo | Instalación |
|---|---|---|
| Edge TTS | online, neural | `pipx install edge-tts` |
| Piper | offline, neural | `pipx install piper-tts` + modelos `.onnx` y `.onnx.json` en `~/.local/share/piper-voices` |
| eSpeak NG | offline, básico | `sudo apt install espeak-ng` |

Cada idioma de voz recuerda su motor, voz y velocidad. Para inglés se sugieren primero las
voces Multilingual de Edge (`en-US-AndrewMultilingualNeural`, `en-US-EmmaMultilingualNeural`…).

## Escribir en español, narrar en inglés

1. En **Idioma de la voz** elegí *Inglés (traducción)*. La tabla muestra las columnas Español
   e Inglés; el editor tiene dos cajas (Tab pasa de una a otra).
2. Escribí el guion en español como siempre (F5, texto, Ctrl+Enter).
3. Traducí, con cualquiera de estas opciones:
   - **IA externa (recomendado)** — *Traducción → Traducir con IA externa* (Ctrl+Shift+A):
     copia instrucciones + guion numerado (con el tiempo máximo de cada frase), lo pegás en
     Claude/ChatGPT, pegás la respuesta y se acomoda sola en cada frase.
   - **Automática** — *Traducción → Configurar traductor*: DeepL (clave gratuita) o una API
     compatible con OpenAI. Con **Ollama** o **LM Studio** funciona sin Internet. Con esto,
     cada frase se traduce sola al agregarla.
   - **A mano** — escribís o corregís la traducción en la segunda caja.
4. Ctrl+G genera las voces en inglés; revisá los avisos rojos (el inglés cambia la duración).
5. Ctrl+E: en *Subtítulos* elegí Español, Inglés o los dos (pistas elegibles en el reproductor).

Con las traducciones en el proyecto podés exportar la misma grabación en español y en inglés:
cambiás el idioma de la voz y exportás de nuevo (las voces quedan en caché).

## Flujo general y atajos

F1 dentro del programa muestra todos los atajos. Los principales: Espacio (reproducir),
F5 (marcar frase), Ctrl+Enter (agregar), Ctrl+L (escuchar la narración sincronizada),
Ctrl+G (generar voces), Ctrl+T (traducir frase), Ctrl+E (exportar).

## Formato de proyecto

`.json` v3: video, idioma del guion, idioma de la voz, una voz por idioma y, en cada
segmento, `texto` + `traducciones` por idioma. Abre también los de la 0.1.x y 0.2.x.

Las claves de API se guardan en `~/.config/essora/luvarek-narrator.conf` con permisos 600.

## Requisitos de ejecución

`ffmpeg` y `ffprobe` (FFmpeg >= 4.4 por `amix normalize=0`).
