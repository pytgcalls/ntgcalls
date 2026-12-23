import argparse
import asyncio
import time

import psutil
from account import connect
from pytgcalls import PyTgCalls
from pytgcalls.types import MediaStream
from pytgcalls.types.raw import AudioParameters
from sampling import cpu_seconds
from sampling import sample


async def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('source')
    parser.add_argument('chats', type=int, nargs='+')
    parser.add_argument('--seconds', type=int, default=40)
    args = parser.parse_args()

    calls = PyTgCalls(await connect())
    await calls.start()
    process = psutil.Process()
    await asyncio.sleep(3)
    base_cpu, base_rss = await sample(process, 15)

    for chat in args.chats:
        await calls.play(
            chat,
            MediaStream(
                args.source,
                audio_parameters=AudioParameters(48000, 2),
                video_flags=MediaStream.Flags.IGNORE,
            ),
        )
        await asyncio.sleep(4)
    await asyncio.sleep(8)

    children = process.children(recursive=True)
    children_start = cpu_seconds(children)
    start = time.monotonic()
    call_cpu, call_rss = await sample(process, args.seconds)
    ffmpeg_cpu = (
        (cpu_seconds(children) - children_start)
        / (time.monotonic() - start)
        * 100
    )

    print(
        f'calls={len(args.chats)} cpu={call_cpu:.2f}% '
        f'ffmpeg_cpu={ffmpeg_cpu:.2f}% idle_cpu={base_cpu:.2f}% '
        f'rss_delta={(call_rss - base_rss) / 1048576:.1f}MiB',
        flush=True,
    )

    for chat in args.chats:
        await calls.leave_call(chat)
    await asyncio.sleep(2)


asyncio.run(main())
