import argparse
import asyncio
import time

import psutil
from account import connect
from aytgcalls import AyClient
from aytgcalls import install_fast_loop
from aytgcalls.exceptions import AytgcallsError
from sampling import cpu_seconds
from sampling import sample

JOIN_ATTEMPTS = 3
RETRY_WAIT = 5


async def play(calls, chat, source):
    for attempt in range(1, JOIN_ATTEMPTS + 1):
        try:
            return await calls.play(chat, source)
        except AytgcallsError as error:
            if attempt == JOIN_ATTEMPTS:
                raise
            print(f'join attempt {attempt} failed: {error}', flush=True)
            await calls.stop(chat)
            await asyncio.sleep(RETRY_WAIT)


async def measure(calls, args):
    process = psutil.Process()
    await asyncio.sleep(3)
    base_cpu, base_rss = await sample(process, 15)

    for chat in args.chats:
        await play(calls, chat, args.source)
        await asyncio.sleep(4)
    await asyncio.sleep(8)

    children = process.children(recursive=True)
    children_start = cpu_seconds(children)
    start = time.monotonic()
    call_cpu, call_rss = await sample(process, args.seconds)
    elapsed = time.monotonic() - start
    ffmpeg_cpu = (cpu_seconds(children) - children_start) / elapsed * 100
    connected = sum(calls.is_connected(chat) for chat in args.chats)

    print(
        f'calls={len(args.chats)} connected={connected} '
        f'cpu={call_cpu:.2f}% ffmpeg_cpu={ffmpeg_cpu:.2f}% '
        f'idle_cpu={base_cpu:.2f}% '
        f'rss_delta={(call_rss - base_rss) / 1048576:.1f}MiB',
        flush=True,
    )


async def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('source')
    parser.add_argument('chats', type=int, nargs='+')
    parser.add_argument('--seconds', type=int, default=40)
    args = parser.parse_args()

    calls = AyClient(await connect())
    await calls.start()
    try:
        await measure(calls, args)
    finally:
        await calls.stop()


install_fast_loop()
asyncio.run(main())
