FROM docker.io/library/python:3.9-slim
RUN pip install --no-cache-dir 'pytgcalls[telethon]==2.1.0' 'telethon==1.24.0' psutil
ENTRYPOINT ["python", "/bench/tgcalls_bench.py"]
