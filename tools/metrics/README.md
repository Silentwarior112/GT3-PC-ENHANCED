# Open Tourist 3 performance monitoring

The game can write an atomic JSON snapshot once a second. The separate Python
exporter serves Prometheus text on **127.0.0.1:9470/metrics**; Grafana reads
Prometheus. No HTTP server or network thread runs inside the game.

```sh
GT3PC_METRICS_FILE=/tmp/gt3pc-metrics.json build/linux-x64-game/bin/gt3pc_vk
python3 tools/metrics/gt3-exporter.py --snapshot /tmp/gt3pc-metrics.json
```

Add a Prometheus job named `gt3` targeting `127.0.0.1:9470`, with a one-second
scrape interval. Import `open-tourist-3.json` into Grafana and select the
Prometheus datasource. The dashboard is titled **Open Tourist 3**, with the existing UID
`gran-turismo-3` so saved links continue to work. It has its own panels and does not modify another project's
dashboard. The included user service uses the snapshot path above.

`install-local.py --metrics-root ~/.local/share/hakux-metrics` integrates with
this machine's existing container services. It validates the proposed full
Prometheus config with `promtool`, backs up the original config, adds a separate
GT3 scrape job, installs a user exporter service, copies the new dashboard into
Grafana's existing provisioning directory, and restarts Prometheus. Existing
jobs, dashboards, datasource, storage volume and retention are retained.

The dashboard includes FPS, mean/p50/p95 frame intervals, CPU cores used, RSS,
renderer execution and presentation wait per picture, texture cache hits and
misses, upload bytes, draw calls, cache size, render targets, internal picture
resolution and collection health. Counters reset with each game process.
Frame intervals include pacing. Histogram percentiles are bucket estimates;
CPU renderer wall times include synchronous waits and **are not GPU timings**.
Validation counters are meaningful when `GT3PC_VULKAN_VALIDATION=1` is set.
GPU timestamps, audio underruns and game-state labels are later additions.

When a process exits or its snapshot is over five seconds old, the exporter
reports `gt3_game_up 0` and removes its game series. Missing snapshots are not
reported as zero FPS. The exporter has no third-party Python dependencies.

```sh
python3 -m unittest discover -s tools/metrics -v
```
