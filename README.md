# net-telemetry-monitor

> **Status: in progress.** The collector reports interface traffic. Latency and packet
> loss probes, the dashboard and alerts are not built yet.

A network monitoring project. A C++17 collector reads interface traffic counters from
`/proc/net/dev`, Prometheus stores them, and Grafana will display them.

> **Important: the collector sees the container's network interfaces, not the Windows
> host's.** It runs in a Linux container with its own network, so `eth0` is the
> container's virtual interface. Its counters show only traffic to and from the collector
> container. They do not show your PC's Wi-Fi or Ethernet traffic, or that of other
> containers.

## Run it

Requires Docker with Docker Compose.

1. Copy `.env.example` to `.env` and set your own Grafana password.
2. Run `docker compose up -d --build`. The first build downloads about 120 MB of compiler
   packages, in addition to the Prometheus and Grafana images.
3. Open Grafana at http://localhost:3000 (user `admin`), Prometheus at http://localhost:9090
   or the raw metrics at http://localhost:9200/metrics.

Stop it with `docker compose down`.

## Collector

| Endpoint | Purpose |
|---|---|
| `GET /metrics` | Traffic counters in Prometheus text format |
| `GET /health` | Returns `ok` while the collector is running |

Bytes, packets, errors and drops are reported for each interface, for example
`net_telemetry_receive_bytes_total{interface="eth0"}`. The `COLLECTOR_PORT` environment
variable sets the port (default 9200).

The parser's unit tests run whenever the image is built, and a failing test stops the build.

## License

[MIT](LICENSE)
