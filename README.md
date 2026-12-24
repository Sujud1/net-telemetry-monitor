# net-telemetry-monitor

> **Status: in progress.** The collector reports interface traffic, latency and packet
> loss, and Grafana shows them on a dashboard. Alerts are not built yet.

A network monitoring project. A C++17 collector pings a list of targets and reads interface
traffic counters from `/proc/net/dev`. Prometheus stores the results, and Grafana
shows them on a dashboard.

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

## Dashboard

Open http://localhost:3000/d/net-telemetry. Grafana loads the dashboard from
`grafana/dashboards/net-telemetry.json`, so there is nothing to set up by hand. To change it,
edit that file: Grafana picks up the change within about 15 seconds.

<!-- Screenshot: take it while the fault is still active. The median latency tile turns green
about 10 seconds after the fault is removed. Save it as docs/dashboard.png, then replace this
comment with:
![Dashboard during a fault on the lab target](docs/dashboard.png)
-->
*Screenshot coming soon.*

| Color | Packet loss | Median latency |
|---|---|---|
| Green | below 1% | below 100 ms |
| Yellow | 1% to 5% | 100 ms to 250 ms |
| Red | 5% or more | 250 ms or more, or no reply |

Gray means **no data**, for example because the collector is stopped.

How to read it:

- **Reachable** and **median latency** cover the last 20 seconds, and **packet loss** covers
  the last minute. A stopped target therefore turns DOWN after about 20 seconds.
- With one ping per second, a minute has about 60 pings, so a single lost ping already shows
  as almost 2%.
- p50 and p95 are estimates. A histogram only stores how many pings fell into each bucket, so
  the value is a guess inside the right bucket. The bucket edges around the color limits are
  75, 100, 110, 125, 150 and 250 ms. With a 100 ms delay on `lab`, the real average was
  100.3 ms and p50 showed 105 ms, the middle of the 100 to 110 ms bucket.
- The windows suit the default 1-second ping interval. If you raise `PROBE_INTERVAL_MS` to
  several seconds or more, make the `[20s]` and `[1m]` windows in the JSON file longer too.

## Collector

| Endpoint | Purpose |
|---|---|
| `GET /metrics` | Traffic counters in Prometheus text format |
| `GET /health` | Returns `ok` while the collector is running |

### Metrics

| Metric | Type | Meaning |
|---|---|---|
| `net_telemetry_probes_sent_total` | counter | Pings sent |
| `net_telemetry_probe_replies_total` | counter | Pings answered before the timeout |
| `net_telemetry_probes_lost_total` | counter | Pings not answered before the timeout |
| `net_telemetry_probe_rtt_seconds` | histogram | Round-trip time of answered pings |
| `net_telemetry_{receive,transmit}_{bytes,packets,errors,drops}_total` | counter | Interface traffic |

Probe metrics have a `target` label and traffic metrics have an `interface` label. Useful
queries:

```
# Packet loss over the last minute, from 0 to 1
rate(net_telemetry_probes_lost_total[1m])
  / (rate(net_telemetry_probes_lost_total[1m]) + rate(net_telemetry_probe_replies_total[1m]))

# Average latency over the last minute, in seconds
rate(net_telemetry_probe_rtt_seconds_sum[1m]) / rate(net_telemetry_probe_rtt_seconds_count[1m])
```

A ping that is still waiting is neither answered nor lost. A reply that arrives after the
timeout is ignored, because that ping was already counted as lost. A ping that cannot be
sent, for example because there is no route, also counts as lost after the timeout.

### Settings

Set these in `.env`, then run `docker compose up -d`.

| Variable | Default | Meaning |
|---|---|---|
| `PROBE_TARGETS` | `cloudflare=1.1.1.1,google=8.8.8.8,lab=172.28.5.10` | `name=address` pairs, IPv4 addresses only |
| `PROBE_INTERVAL_MS` | `1000` | Time between pings to each target (10 to 3600000) |
| `PROBE_TIMEOUT_MS` | `2000` | How long to wait for a reply (1 to 60000) |

The collector runs as a normal user without any capabilities. It uses Linux's unprivileged
ICMP sockets, which Docker allows by default.

### Tests

The unit tests run whenever the image is built, and a failing test stops the build. They
need no network.

## Break the network on purpose

`lab` is a small container that exists only to be broken. These commands affect its network
and nothing else:

```
docker compose exec lab tc qdisc add dev eth0 root netem delay 100ms      # slow
docker compose exec lab tc qdisc replace dev eth0 root netem loss 20%     # lossy
docker compose exec lab tc qdisc del dev eth0 root                        # back to normal
docker compose stop lab                                                   # unreachable
docker compose start lab
```

Restarting the container also removes the fault. The Compose network uses the fixed subnet
`172.28.5.0/24`, so that `lab` always has the same address.

## Known limitations

- **The clock in Docker Desktop can run slow.** On the Windows PC used for development, the
  clock of Docker's Linux VM counted 82.6 seconds in 90.1 real seconds, about 8% too few.
  Windows itself matched an internet time server. A full restart of Docker Desktop and WSL
  did not fix it (it was about 10% slow before), and the cause is not known. The collector
  measures time with that clock, so on this PC:
  - Pings go out about every 1.1 seconds instead of every second.
  - Latencies read 8% to 10% too low: a real 20 ms shows as about 18 ms.
  - Packet loss percentages are not affected, because they compare counts.
  - Times such as "seconds to detect a fault" must be measured with a clock outside Docker.

  To check your own PC, run `docker compose exec lab cat /proc/uptime` twice, about 60 seconds
  apart by a real clock. The first number should grow by the same amount.

## License

[MIT](LICENSE)
