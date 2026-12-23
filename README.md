# net-telemetry-monitor

> **Status: in progress.** Only the Prometheus and Grafana base is in place so far.

A network monitoring project. The plan is a C++17 collector that measures latency,
packet loss and interface traffic, with Prometheus storing the metrics and Grafana
displaying them.

## Run it

Requires Docker with Docker Compose.

1. Copy `.env.example` to `.env` and set your own Grafana password.
2. Run `docker compose up -d`.
3. Open Grafana at http://localhost:3000 (user `admin`) or Prometheus at http://localhost:9090.

Stop it with `docker compose down`.

## License

[MIT](LICENSE)
