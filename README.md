# net-telemetry-monitor

[![CI](https://github.com/Sujud1/net-telemetry-monitor/actions/workflows/ci.yml/badge.svg?branch=main)](https://github.com/Sujud1/net-telemetry-monitor/actions/workflows/ci.yml)
[![coverage](https://img.shields.io/endpoint?url=https://raw.githubusercontent.com/Sujud1/net-telemetry-monitor/badges/coverage.json)](https://github.com/Sujud1/net-telemetry-monitor/actions/workflows/ci.yml)

A small network monitoring system. A C++17 collector pings a list of targets and measures latency,
packet loss and network traffic; Prometheus stores the results, Grafana shows them live, and
Alertmanager sends an email when something breaks. It also includes a container that you can break
on purpose, to measure how fast a fault is detected.

![Dashboard during a fault on the lab target](docs/dashboard.png)

*A fault on `lab`: 100 ms of delay and 20% packet loss. The tile shows 34.7% because one minute is only about 50 pings; over the whole fault, loss was 20.3%.*

## Quick start

You need Git and Docker with Docker Compose. The first start downloads about 820 MB.

1. Clone the repository and go into its folder:

   ```
   git clone https://github.com/Sujud1/net-telemetry-monitor.git
   cd net-telemetry-monitor
   ```

2. Copy the settings file, then open `.env` and replace `change-me` with your own Grafana password:

   ```
   cp .env.example .env
   ```

3. Build and start everything:

   ```
   docker compose up -d --build
   ```

4. Open the dashboard at http://localhost:3000/d/net-telemetry. The user is `admin`, and the
   password is the one from `.env`. The graphs need about a minute to fill.

| Page | Address |
|---|---|
| Grafana dashboard | http://localhost:3000/d/net-telemetry |
| Alert emails (local test inbox) | http://localhost:8025 |
| Prometheus alerts | http://localhost:9090/alerts |
| Raw metrics | http://localhost:9200/metrics |

All ports are open to your own computer only. Stop everything with `docker compose down`. Add `-v`
to also delete the stored data.

## Measured results

I added 20% packet loss to `lab` 10 times, each time at a random moment, and measured the time
until the alert fired:

| Result | Value |
|---|---|
| Faults detected | 10 of 10 |
| Median time to detect | **37.6 s** |
| Fastest and slowest | 20.8 s and 44.4 s |
| False alarms in 15 minutes without a fault | 0 |

All runs, in order: 42.1, 33.0, 44.4, 36.7, 39.6, 32.0, 20.8, 37.1, 38.0 and 39.7 seconds.

Most of the time goes to losing enough pings to pass 5% of the 1-minute window (about 3 pings,
each counted as lost after 2 seconds). The rest is the wait for the next 5-second scrape and rule
check, plus the 10-second wait that prevents false alarms. Times use the Windows clock, because
the clock in Docker is slow (see [Known limitations](#known-limitations)).

To repeat this with Python 3 while the project is running:

```
python scripts/measure_detection.py --runs 10             # takes about 27 minutes
python scripts/measure_detection.py --watch-minutes 15    # no fault, count false alarms
```

The script removes the fault even if it crashes or you press Ctrl+C. A run without an alert
within 2 minutes counts as "not detected".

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

## Dashboard

Grafana loads the dashboard from
`grafana/dashboards/net-telemetry.json`, so there is nothing to set up by hand. To change it,
edit that file: Grafana picks up the change within about 15 seconds.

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

## Alerts

Prometheus checks the rules in `prometheus/alerts.yml` every 5 seconds. See their state at
http://localhost:9090/alerts.

| Alert | Fires when this lasts 10 seconds |
|---|---|
| `HighPacketLoss` | A target lost more than 5% of its pings over the last minute |
| `TargetUnreachable` | A target answered no ping in the last 20 seconds |
| `CollectorDown` | Prometheus cannot read the collector |

One lost ping in a minute is only about 2%, so it does not cause an alert. Test the rules with:

```
docker compose run --rm --no-deps --entrypoint promtool prometheus test rules /etc/prometheus/alerts_test.yml
```

After changing the rules, run `docker compose restart prometheus`.

### Emails

By default, Alertmanager sends its emails to [Mailpit](https://mailpit.axllent.org), a test inbox
in Docker. Open it at http://localhost:8025. No account or password is needed, and no email leaves
your computer. Mailpit keeps emails in memory, so restarting it empties the inbox.

You get one email when an alert fires and one when it is resolved. Each shows the target, the
problem, the value and the start time. To avoid many emails for one problem:

- Alerts of the same kind are sent together, so an internet outage is one email that lists all
  targets. If some of them recover earlier, an update is sent.
- While a target is unreachable, its packet loss alert is hidden.
- Alertmanager waits 30 seconds for related alerts before the first email, and checks for changes
  once a minute. The measured times above do not include this wait.
- While a problem continues, there is one reminder every 24 hours.

To see both emails, add a fault, wait about 90 seconds, remove it, and wait about 2 minutes:

```
docker compose exec lab tc qdisc add dev eth0 root netem loss 20%
docker compose exec lab tc qdisc del dev eth0 root
```

![Email for a firing HighPacketLoss alert](docs/email.png)

*The email sent when packet loss on `lab` passed 5%.*

![Mailpit inbox with firing and resolved emails](docs/email-inbox.png)

*The inbox after four test problems: each one sent one FIRING and one RESOLVED email.*

"Fired at" is when the alert fired, in UTC, which is later than the start of the fault.

**To use a real email address**, set these in `.env`, then run `docker compose up -d`:

| Variable | Meaning |
|---|---|
| `SMTP_HOST` | Mail server and port, for example `smtp.example.com:587`. Empty means the test inbox |
| `SMTP_USERNAME`, `SMTP_PASSWORD` | Login for the mail server |
| `ALERT_EMAIL_FROM`, `ALERT_EMAIL_TO` | Sender and receiver |

Git ignores `.env`, so the password is never committed. A real mail server must support
encryption (TLS), otherwise nothing is sent.

## Collector

| Endpoint | Purpose |
|---|---|
| `GET /metrics` | All measurements in Prometheus text format |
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
need no network. GitHub Actions builds the images and runs the unit tests and the alert rule
tests on every push.

There are 31 unit test cases. They run **38% of the collector's lines** (189 of 492), measured
with gcovr. Files without tests are included and count as 0%.

| Part of the collector | Line coverage |
|---|---|
| Parsing, probe tracking, histogram, target list, metrics output | 94% to 100% per file |
| Settings, HTTP server, ICMP sockets, probe thread, file reading, `main` | 0% |

The second group talks to the network or the operating system, or reads the environment, and has
no unit tests yet. The [fault runs](#measured-results) use the complete program, but they do not
count toward this number.

To build with coverage flags, set `-DENABLE_COVERAGE=ON`. The `coverage` job in
[`ci.yml`](.github/workflows/ci.yml) shows all the commands.

## Known limitations

- **Only container traffic is measured.** The collector sees the network interfaces of its own
  container, not your PC's Wi-Fi or Ethernet.
- **Docker's clock was slow on my Windows PC**, by 8% to 10% (82.6 seconds counted in 90.1 real
  seconds). Restarting Docker and WSL did not fix it, and I do not know the cause.
  - Latencies therefore read 8% to 10% too low. Packet loss is not affected.
  - The clock catches up by jumping about 3 seconds forward every 33 seconds, which can make
    Prometheus skip a rule check. In 2 of the 10 runs, the alert fired about 5 seconds early.
  - To check your PC, run `docker compose exec lab cat /proc/uptime` twice, 60 seconds apart. The
    first number should grow by 60.
- **p50 and p95 are estimates** from histogram buckets. With a real average of 100.3 ms, p50
  showed 105 ms.
- **"Resolved" can be wrong if the collector stops** during an alert, because there is no more data.
  `CollectorDown` then fires too.

## License

[MIT](LICENSE)
