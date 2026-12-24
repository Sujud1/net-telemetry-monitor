"""Measure how long the HighPacketLoss alert takes to fire, or watch for false alarms.

    python scripts/measure_detection.py --runs 10
    python scripts/measure_detection.py --watch-minutes 15

Run it on the host, not in a container: it uses the host's clock, because the
clock inside Docker Desktop can be slow. It needs only Python and Docker.
"""

import argparse
import json
import random
import statistics
import subprocess
import sys
import time
import urllib.request
from pathlib import Path

ALERTS_URL = "http://127.0.0.1:9090/api/v1/alerts"
METRICS_URL = "http://127.0.0.1:9200/metrics"
ALERT = "HighPacketLoss"
POLL_SECONDS = 0.5
CLEAN_SECONDS = 65  # a little more than the alert's 1-minute window

IN_LAB = ["docker", "compose", "exec", "-T", "lab"]
SHOW_FAULT = [*IN_LAB, "tc", "qdisc", "show", "dev", "eth0"]
REMOVE_FAULT = [*IN_LAB, "tc", "qdisc", "del", "dev", "eth0", "root"]

# Runs inside the lab container. It waits for a line, adds the fault, and removes
# it when its input closes. Windows and Linux close that input whenever this
# program ends, so the fault goes away even if the program is killed.
FAULT_SCRIPT = """
echo ready
read -r go || exit 1
tc qdisc add dev eth0 root netem loss 20% || exit 1
trap 'tc qdisc del dev eth0 root' EXIT
echo started
cat > /dev/null
"""

# Keeps Ctrl+C away from the docker commands, so that they can still clean up
if sys.platform == "win32":
    OWN_GROUP = {"creationflags": subprocess.CREATE_NEW_PROCESS_GROUP}
else:
    OWN_GROUP = {"start_new_session": True}
DOCKER = {"cwd": Path(__file__).resolve().parent.parent, "text": True, **OWN_GROUP}


def fault_active():
    result = subprocess.run(SHOW_FAULT, capture_output=True, check=True, timeout=30, **DOCKER)
    return "netem" in result.stdout


class Fault:
    """20% packet loss on lab for as long as the "with" block runs."""

    def __enter__(self):
        self.process = subprocess.Popen(
            [*IN_LAB, "sh", "-c", FAULT_SCRIPT],
            stdin=subprocess.PIPE, stdout=subprocess.PIPE, **DOCKER)
        try:
            self.expect("ready")
            self.started_at = time.perf_counter()
            self.process.stdin.write("go\n")
            self.process.stdin.flush()
            self.expect("started")
        except BaseException:
            self.remove()
            raise
        return self

    def __exit__(self, *_):
        self.remove()

    def expect(self, word):
        if self.process.stdout.readline().strip() != word:
            raise RuntimeError("could not add the fault to lab")

    def remove(self):
        try:
            self.process.stdin.close()
            self.process.wait(timeout=10)
        finally:
            # Do not trust the first way: look, and remove the fault if needed
            if fault_active():
                subprocess.run(REMOVE_FAULT, check=True, timeout=30, **DOCKER)


def get(url):
    with urllib.request.urlopen(url, timeout=5) as response:
        return response.read().decode()


def active_alerts():
    """Maps (alert name, target) to "pending" or "firing"."""
    alerts = json.loads(get(ALERTS_URL))["data"]["alerts"]
    return {(a["labels"]["alertname"], a["labels"].get("target", "-")): a["state"] for a in alerts}


def wait_until_clean():
    """Waits until lab has had no alert and no lost ping for CLEAN_SECONDS."""
    give_up_at = time.perf_counter() + 5 * 60
    clean_since, lost_before = time.perf_counter(), None
    while time.perf_counter() - clean_since < CLEAN_SECONDS:
        if time.perf_counter() > give_up_at:
            raise RuntimeError("lab did not stay healthy for a minute")
        lost = next(line for line in get(METRICS_URL).splitlines()
                    if line.startswith('net_telemetry_probes_lost_total{target="lab"}'))
        if lost != lost_before or any(target == "lab" for _, target in active_alerts()):
            clean_since, lost_before = time.perf_counter(), lost
        time.sleep(1)


def measure_once(timeout):
    """Returns the seconds until the alert was pending and firing, or None."""
    pending = None
    with Fault() as fault:
        while True:
            try:
                state = active_alerts().get((ALERT, "lab"))
            except OSError as error:
                print(f"  could not read the alerts: {error}", flush=True)
                state = None
            seconds = time.perf_counter() - fault.started_at
            if seconds > timeout:
                return pending, None
            if state and pending is None:
                pending = seconds
            if state == "firing":
                return pending, seconds
            time.sleep(POLL_SECONDS)


def measure(runs, timeout):
    results = []
    try:
        for run in range(1, runs + 1):
            wait_until_clean()
            # A random moment, so that runs do not all start at the same point
            # of Prometheus's 5-second cycle
            time.sleep(random.uniform(0, 15))
            pending, firing = measure_once(timeout)
            results.append((pending, firing))
            print(f"run {run}: pending {show(pending)}, firing {show(firing)}", flush=True)
    finally:
        report(results, runs)


def show(seconds):
    return "not detected" if seconds is None else f"{seconds:.1f} s"


def report(results, planned):
    print("\n| Run | Pending after | Firing after |\n|---|---|---|")
    for run, (pending, firing) in enumerate(results, 1):
        print(f"| {run} | {show(pending)} | {show(firing)} |")
    detected = [firing for _, firing in results if firing is not None]
    print(f"\n{planned} runs planned, {len(results)} finished, {len(detected)} detected")
    if detected:
        print(f"Detected runs: median {statistics.median(detected):.1f} s, "
              f"minimum {min(detected):.1f} s, maximum {max(detected):.1f} s")


def watch(minutes):
    """Reports every alert that becomes pending or firing while there is no fault."""
    # Otherwise an alert left over from an earlier fault counts as a false alarm
    print("waiting for a minute without lost pings", flush=True)
    wait_until_clean()
    print(f"watching all alerts for {minutes:g} minutes", flush=True)
    start = time.perf_counter()
    before, seen, failed_checks = {}, {"pending": 0, "firing": 0}, 0
    try:
        while time.perf_counter() - start < minutes * 60:
            try:
                now = active_alerts()
            except OSError:
                failed_checks += 1
            else:
                for alert, state in now.items():
                    if before.get(alert) != state:
                        seen[state] += 1
                        print(f"{time.strftime('%H:%M:%S')} {alert[0]} {alert[1]}: {state}",
                              flush=True)
                before = now
            time.sleep(POLL_SECONDS)
    finally:
        print(f"watched {(time.perf_counter() - start) / 60:.1f} minutes: "
              f"{seen['firing']} fired, {seen['pending']} became pending, "
              f"{failed_checks} failed checks")


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--runs", type=int, default=10)
    parser.add_argument("--timeout", type=float, default=120,
                        help="seconds before a run counts as not detected")
    parser.add_argument("--watch-minutes", type=float,
                        help="add no fault, only count alerts")
    options = parser.parse_args()

    if fault_active():
        sys.exit("lab already has a fault. Remove it first:\n  " + " ".join(REMOVE_FAULT))
    try:
        if options.watch_minutes:
            watch(options.watch_minutes)
        else:
            measure(options.runs, options.timeout)
    except KeyboardInterrupt:
        sys.exit("stopped with Ctrl+C")
    finally:
        print("fault still active!" if fault_active() else "no fault is active", flush=True)


if __name__ == "__main__":
    main()
