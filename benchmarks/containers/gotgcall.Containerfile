FROM docker.io/library/golang:1.27 AS build
WORKDIR /src
COPY gotgcall/ .
RUN CGO_ENABLED=0 go build -o /gotgcall-bench .

FROM docker.io/library/debian:stable-slim
RUN apt-get update && apt-get install -y --no-install-recommends ffmpeg ca-certificates
COPY --from=build /gotgcall-bench /usr/local/bin/gotgcall-bench
ENTRYPOINT ["gotgcall-bench"]
