FROM docker.io/library/python:3.12
RUN pip install --no-cache-dir 'aytgcalls[fast]==0.7.0' psutil
ENTRYPOINT ["python", "/bench/aytgcalls_bench.py"]
