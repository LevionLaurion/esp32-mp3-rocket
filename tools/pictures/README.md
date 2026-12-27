# Moving pictures for stories

| ![Lighthouse](lighthouse.gif) | ![Sheep](sheep.gif) | ![Fire engine](fire_engine.gif) |
|:-:|:-:|:-:|

Turns an audio story into small animated picture-book scenes that follow the plot on the rocket's display.

1. **Transcribe** the MP3 locally with Whisper (GPU recommended, CPU works but is slow)
2. **Find motifs** in the transcript with Claude, or locally with Ollama
3. **Paint**: Claude describes the scene as shapes and motion, your PC draws it as a 240x200 film

No people, no characters from the story, only places, things, animals and weather.

## Use

```
pip install -r tools/pictures/requirements.txt
```

You also need `ffmpeg` and an Anthropic API key in a file `.env` in the project folder: `ANTHROPIC_API_KEY=...`

```
python tools/pictures/album.py A0001 --holen --malen --je-folge --bringen
```

`--holen` copies the album from the rocket to `karte/`, `--malen` paints the album picture, `--je-folge` adds up to 3 pictures per track, `--bringen` sends them to the rocket. If `speakerrocket.local` is not found, set `BOX=http://<ip>`.

Try the drawing part without a key: `python tools/pictures/szenen.py` writes the example scenes to `karte/`.

## Good to know

- One picture costs roughly $0.40 in API usage.
- The audio stays on your PC. The transcript is sent to the Claude API, unless you use `--ollama` in `motive.py` for step 2; painting always uses Claude.
- `karte/` holds your music, transcripts and pictures and is ignored by git. Only use stories you own, and keep the results to yourself.
