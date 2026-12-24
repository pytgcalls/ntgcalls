# Benchmarks

These scripts measure the CPU and memory a process spends streaming audio into Telegram group calls. They produce the numbers in the [main README](../README.md#benchmarks).

## What is measured
Each script starts its client, measures the idle process for 15 seconds, joins one group call per chat, waits 8 seconds and then samples the process for 40 seconds. It prints:

- `cpu`: the CPU used while streaming, as a share of one core.
- `idle_cpu`: the CPU used before joining.
- `rss_delta`: the memory added by the calls.
- `ffmpeg_cpu` (all but the official tgcalls): the CPU used by the FFmpeg processes that read the source. Add it to `cpu` for the total.
- `connected` (tgcalls, aytgcalls and gotgcall): the calls still connected at the end. Discard a run if it is lower than `calls`.

## Run everything
You need Podman or Docker, FFmpeg, `pip install py-tgcalls psutil`, and an account in at least 5 groups with an active video chat where it can speak. With 10 groups the runner alternates them, which makes failed joins rarer.

Create `~/.config/ntgbench.env`, readable only by you. It gives full access to the account: never share or commit it.

```bash
TG_API_ID=12345
TG_API_HASH=...
TG_SESSION=...
TG_CHATS=-1001111111111 -1002222222222 ...
```

`TG_SESSION` is a Telethon string session:

```bash
pip install telethon
python -c "from telethon.sync import TelegramClient as C; from telethon.sessions import StringSession as S; print(C(S(), int(input('API ID: ')), input('API hash: ')).start().session.save())"
```

Then run everything with one command. `--source` is only needed the first time:

```bash
python benchmarks/run.py --source track.flac
```

It builds one container per engine, takes three valid runs per row, and updates [results.json](results.json), the banner and the table in the main README. The first time, MadelineProto also asks to log in. Close the other programs: the run takes a few hours, mostly pauses that keep Telegram from limiting the account.

- `--quick` tries one call per engine without saving anything.
- `--resume` continues an interrupted run.
- `--engines ntgcalls gotgcall` measures only those engines.
- `--rows 5-opus` measures only those rows: `1-pcm`, `1-opus`, `5-pcm` and `5-opus`.
- `--runs 5` changes the number of valid runs.

The processor and the versions at the bottom of the banner are the `note` in [results.json](results.json): update it by hand when they change.

The same test can change by 20% or more during the day, so compare only values measured in the same session.

A run is discarded if a call does not connect or drops during the measurement. After three discarded runs a row is given up, and it stays "not measured" if it has no valid run. The official tgcalls only accepts PCM, so its Opus rows are its PCM result plus the CPU FFmpeg needs to decode each stream. Audio files, logs and the MadelineProto session are kept in `~/.cache/ntgcalls-benchmarks`.

To measure a local build of NTgCalls, set `PYTHONPATH` to its folder:

```bash
PYTHONPATH=build/ntgcalls python benchmarks/run.py
```

## Add an engine
1. Write a script that takes a source and the chats, and prints the values above on one line starting with `calls=`.
2. Add `containers/<id>.Containerfile` to run it.
3. Add the engine to `engines` in [results.json](results.json) and a `null` to every scenario. `color` is one of `blue`, `orange`, `aqua`, `yellow`, `magenta`, `green`, `violet` and `red`; without it, the first free color is used.

`python benchmarks/banner.py` redraws the banner alone.
