import asyncio
import time

import psutil


def cpu_seconds(processes):
    total = 0.0
    for process in processes:
        try:
            times = process.cpu_times()
            total += times.user + times.system
        except psutil.NoSuchProcess:
            pass
    return total


async def sample(process, seconds):
    start_cpu = cpu_seconds([process])
    start = time.monotonic()
    peak = 0
    for _ in range(seconds):
        await asyncio.sleep(1)
        peak = max(peak, process.memory_info().rss)
    return (cpu_seconds([process]) - start_cpu) / (
        time.monotonic() - start
    ) * 100, peak
