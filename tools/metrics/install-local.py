#!/usr/bin/env python3
"""Connect Open Tourist 3 to this machine's existing user Prometheus/Grafana services."""
import argparse
from pathlib import Path
import shutil
import subprocess


def run(*arguments, **kwargs):
    return subprocess.run(arguments, check=True, **kwargs)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--metrics-root", type=Path, required=True)
    args = parser.parse_args()
    source = Path(__file__).resolve().parent
    prometheus = args.metrics_root / "prometheus/prometheus.yml"
    dashboards = args.metrics_root / "grafana/dashboards"
    if not prometheus.is_file() or not dashboards.is_dir():
        parser.error("existing Prometheus configuration and Grafana dashboard directory are required")
    current = prometheus.read_text()
    addition = """  - job_name: gt3
    scrape_interval: 1s
    scrape_timeout: 1s
    static_configs:
      - targets: ['127.0.0.1:9470']
        labels:
          instance: zenbox
"""
    updated = current if "job_name: gt3\n" in current else current.rstrip() + "\n" + addition
    # Validate the complete proposed config before touching the running one.
    run("podman", "exec", "-i", "systemd-hakux-prometheus", "/bin/promtool", "check", "config", "/dev/stdin",
        input=updated, text=True)
    installed = Path.home() / ".local/share/gt3pc-metrics"
    installed.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(source / "gt3-exporter.py", installed / "gt3-exporter.py")
    units = Path.home() / ".config/systemd/user"
    units.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(source / "gt3-exporter.service", units / "gt3-exporter.service")
    # Reuse the provisioned path and dashboard UID on upgrade.
    shutil.copyfile(source / "open-tourist-3.json", dashboards / "gran-turismo-3.json")
    if updated != current:
        backup = prometheus.with_suffix(".yml.before-gt3")
        if not backup.exists():
            shutil.copyfile(prometheus, backup)
        prometheus.write_text(updated)
    run("systemctl", "--user", "daemon-reload")
    run("systemctl", "--user", "enable", "--now", "gt3-exporter.service")
    run("systemctl", "--user", "restart", "gt3-exporter.service")
    # Recreate the existing container to guarantee it sees the config bind mount.
    run("systemctl", "--user", "restart", "hakux-prometheus.service")
    print("Open Tourist 3 exporter installed on 127.0.0.1:9470; dedicated dashboard provisioned.")


if __name__ == "__main__":
    main()
