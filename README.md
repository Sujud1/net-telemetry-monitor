# net-telemetry-monitor

A network monitoring project. A C++17 collector pings a list of targets and reads interface
traffic counters from `/proc/net/dev`. Prometheus stores the results and
checks alert rules, Alertmanager sends emails, and Grafana shows the results on a dashboard.

> **Important: the collector sees the container's network interfaces, not the Windows
> host's.** It runs in a Linux container with its own network, so `eth0` is the
> container's virtual interface. Its counters show only traffic to and from the collector
> container. They do not show your PC's Wi-Fi or Ethernet traffic, or that of other
> containers.

## Run it

Requires Docker with Docker Compose.

1. Copy `.env.example` to `.env` and set your own Grafana password.
2. Run `docker compose up -d --build`. The first build downloads about 120 MB of compiler
   packages, in addition to the other images.
3. Open Grafana at http://localhost:3000 (user `admin`), Prometheus at http://localhost:9090
   or the raw metrics at http://localhost:9200/metrics. Alert emails arrive in a local test
   inbox at http://localhost:8025.

Stop it with `docker compose down`.

## Dashboard

Open http://localhost:3000/d/net-telemetry. Grafana loads the dashboard from
`grafana/dashboards/net-telemetry.json`, so there is nothing to set up by hand. To change it,
edit that file: Grafana picks up the change within about 15 seconds.

![Dashboard during a fault on the lab target](docs/dashboard.png)

*A fault on `lab`: 100 ms of delay and 20% packet loss. The tile shows 34.7% because one minute is only about 50 pings; over the whole fault, loss was 20.3%.*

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
  once a minute. The detection times below do not include this wait.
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

"Fired at" is when the alert fired, in UTC, which is later than the start of the fault. If the
collector stops while another alert is active, that alert is also reported as resolved, because
there is no more data about it. `CollectorDown` then fires.

**To use a real email address**, set these in `.env`, then run `docker compose up -d`:

| Variable | Meaning |
|---|---|
| `SMTP_HOST` | Mail server and port, for example `smtp.example.com:587`. Empty means the test inbox |
| `SMTP_USERNAME`, `SMTP_PASSWORD` | Login for the mail server |
| `ALERT_EMAIL_FROM`, `ALERT_EMAIL_TO` | Sender and receiver |

Git ignores `.env`, so the password is never committed. A real mail server must support
encryption (TLS), otherwise nothing is sent.

### How fast is a fault detected?

`scripts/measure_detection.py` adds 20% packet loss to `lab` at a random moment, waits for
`HighPacketLoss` to fire, and removes the fault. Results of 10 runs:

| | Seconds from fault to firing |
|---|---|
| Median | **37.6** |
| Minimum | 20.8 |
| Maximum | 44.4 |

All 10 faults were detected. All runs, in order: 42.1, 33.0, 44.4, 36.7, 39.6, 32.0, 20.8, 37.1,
38.0, 39.7. In 15 minutes without a fault, no alert fired.

Most of the time goes to losing enough pings to pass 5% of the 1-minute window (about 3 pings,
each counted as lost after 2 seconds), and the rest is the wait for the next 5-second scrape
and rule check, plus the 10-second wait that prevents false alarms. Times use the Windows clock,
because the clock in Docker is slow (see [Known limitations](#known-limitations)).

Run it yourself with Python 3 while the project is running. Ten runs take about 20 minutes:

```
python scripts/measure_detection.py --runs 10
python scripts/measure_detection.py --watch-minutes 15    # no fault, count false alarms
```

The script removes the fault even if it crashes or you press Ctrl+C. A run without an alert
within 2 minutes counts as "not detected".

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
  - The clock is corrected by jumping about 3 seconds forward every 33 seconds, which can make
    Prometheus skip a rule check. In 2 of the 10 detection runs this cut the 10-second wait to
    about 5 real seconds, so those alerts fired about 5 seconds early.

  To check your own PC, run `docker compose exec lab cat /proc/uptime` twice, about 60 seconds
  apart by a real clock. The first number should grow by the same amount.

## License

[MIT](LICENSE)
