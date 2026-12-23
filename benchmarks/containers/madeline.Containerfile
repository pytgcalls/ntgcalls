FROM docker.io/danog/madelineproto:latest
WORKDIR /work
ENTRYPOINT ["php", "/bench/madeline_bench.php"]
