# NIXL Telemetry → Chakra Execution Trace Converter

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Convert NIXL telemetry ring-buffer files into per-agent Chakra ET JSON traces so Chakra can analyze KV-cache transfer workloads from NIXL-powered inference engines (e.g., VLLM + Dynamo).

**Architecture:** An offline Python converter reads NIXL shared-memory ring-buffer files (one per agent, written when `NIXL_TELEMETRY_ENABLE=true`), groups sequential events into per-transfer records, and emits one Chakra ET JSON file per agent. No external dependencies are required beyond what is already in the venv (the `chakra` Python package is not present; JSON output mirrors the Chakra ET schema for future protobuf upgrade).

**Tech Stack:** Python 3, ctypes/mmap (already used in `telemetry_reader.py`), stdlib json, pytest

---

## Context

NIXL emits telemetry events in a cyclic ring buffer (mmap'd file at `$NIXL_TELEMETRY_DIR/<agent_name>`). For each transfer, a sequence of events is written:

```
agent_tx_bytes / agent_rx_bytes  (TRANSFER, cat=1) → byte count for this request
agent_xfer_post_time             (PERFORMANCE, cat=5) → us from start to backend post
agent_xfer_time                  (PERFORMANCE, cat=5) → us from start to completion
```

Because the timestamp is recorded **after** completion:
- `start_us = timestamp_us - agent_xfer_time`

Agent names come from filenames in `NIXL_TELEMETRY_DIR`. Rank = sorted index.
Direction: `agent_tx_bytes` → `COMM_SEND_NODE`; `agent_rx_bytes` → `COMM_RECV_NODE`.

Existing reusable code: `examples/python/telemetry_reader.py`
- `SharedRingBuffer`, `NixlTelemetryEvent`, `BufferHeader`, `NIXL_TELEMETRY_*` constants

---

## File Map

| File | Role |
|---|---|
| `examples/python/nixl_to_chakra.py` | Main converter (parse → group → serialize) |
| `examples/python/test_nixl_to_chakra.py` | Unit tests (pytest) |

---

## Task 0: Write this plan to the repo

**Files:**
- Create: `docs/nixl_chakra_trace.md`

- [ ] **Step 0.1: Copy this plan file into the repo**

```bash
cp /home/bcoutinho/.claude/plans/shimmering-sleeping-zebra.md \
   /home/scratch.bcoutinho_other/chakra/nixl/nixl/docs/nixl_chakra_trace.md
```

---

## Task 1: Parse telemetry file into event list

**Files:**
- Modify: `examples/python/nixl_to_chakra.py` (create)
- Test: `examples/python/test_nixl_to_chakra.py` (create)

- [ ] **Step 1.1: Write the failing test**

```python
# examples/python/test_nixl_to_chakra.py
import ctypes, mmap, os, struct, tempfile
import pytest
from nixl_to_chakra import read_telemetry_events, NixlEvent

# ---- helpers to build a synthetic ring buffer file ----

TELEMETRY_VERSION = 1
MAX_EVENT_NAME_LEN = 32

class _Event(ctypes.Structure):
    _pack_ = 1
    _fields_ = [
        ("timestamp_us", ctypes.c_uint64),
        ("category", ctypes.c_int),
        ("event_name", ctypes.c_char * MAX_EVENT_NAME_LEN),
        ("_padding", ctypes.c_uint32),
        ("value", ctypes.c_uint64),
    ]

class _Header(ctypes.Structure):
    _pack_ = 1
    _fields_ = [
        ("write_pos", ctypes.c_size_t),
        ("read_pos", ctypes.c_size_t),
        ("version", ctypes.c_uint32),
        ("expected_version", ctypes.c_uint32),
        ("capacity", ctypes.c_size_t),
        ("mask", ctypes.c_size_t),
    ]

def make_ring_buffer_file(events: list[dict]) -> str:
    """Write a synthetic ring buffer file with given events. Returns file path."""
    capacity = 64  # power of two
    header_size = ctypes.sizeof(_Header)
    event_size = ctypes.sizeof(_Event)
    total_size = header_size + event_size * capacity

    tmp = tempfile.NamedTemporaryFile(delete=False)
    tmp.write(b'\x00' * total_size)
    tmp.flush()
    tmp.close()

    fd = os.open(tmp.name, os.O_RDWR)
    mm = mmap.mmap(fd, total_size, mmap.MAP_SHARED, mmap.PROT_READ | mmap.PROT_WRITE)

    header = _Header.from_buffer(mm)
    header.version = TELEMETRY_VERSION
    header.expected_version = TELEMETRY_VERSION
    header.capacity = capacity
    header.mask = capacity - 1
    header.write_pos = 0
    header.read_pos = 0

    data = (_Event * capacity).from_buffer(mm, header_size)
    for i, ev in enumerate(events):
        data[i].timestamp_us = ev["timestamp_us"]
        data[i].category = ev["category"]
        data[i].event_name = ev["event_name"].encode()
        data[i].value = ev["value"]

    header.write_pos = len(events)
    mm.flush()
    mm.close()
    os.close(fd)
    return tmp.name


def test_read_telemetry_events_returns_list_of_NixlEvent():
    path = make_ring_buffer_file([
        {"timestamp_us": 1_000_100, "category": 1, "event_name": "agent_tx_bytes", "value": 640},
        {"timestamp_us": 1_000_200, "category": 5, "event_name": "agent_xfer_post_time", "value": 50},
        {"timestamp_us": 1_000_300, "category": 5, "event_name": "agent_xfer_time", "value": 200},
    ])
    events = read_telemetry_events(path)
    assert len(events) == 3
    assert events[0].event_name == "agent_tx_bytes"
    assert events[0].value == 640
    assert events[1].event_name == "agent_xfer_post_time"
    assert events[2].event_name == "agent_xfer_time"
    os.unlink(path)
```

- [ ] **Step 1.2: Run test to verify it fails**

```bash
cd examples/python && python -m pytest test_nixl_to_chakra.py::test_read_telemetry_events_returns_list_of_NixlEvent -v
```
Expected: `ModuleNotFoundError: No module named 'nixl_to_chakra'`

- [ ] **Step 1.3: Implement `read_telemetry_events` and `NixlEvent`**

```python
#!/usr/bin/env python3
# SPDX-FileCopyrightText: Copyright (c) 2025-2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
# SPDX-License-Identifier: Apache-2.0

"""
nixl_to_chakra.py — convert NIXL telemetry ring-buffer files to Chakra ET JSON.

Usage:
    python3 examples/python/nixl_to_chakra.py \
        --telemetry_dir /tmp/nixl_telemetry/basic_two_peers \
        --output_dir /tmp/nixl_chakra_traces

Output: one JSON file per agent in output_dir, named <agent_name>.json
"""

import argparse
import json
import os
import sys
from dataclasses import dataclass
from pathlib import Path

# Reuse ring-buffer machinery from telemetry_reader
sys.path.insert(0, str(Path(__file__).parent))
from telemetry_reader import SharedRingBuffer, TELEMETRY_VERSION


@dataclass
class NixlEvent:
    timestamp_us: int   # microseconds since epoch (recorded at completion)
    category: int       # NIXL_TELEMETRY_* constant
    event_name: str     # decoded, null-stripped name
    value: int          # meaning depends on event_name


def read_telemetry_events(file_path: str) -> list[NixlEvent]:
    """Drain all events from a NIXL ring-buffer file and return them in order."""
    buf = SharedRingBuffer(file_path, version=TELEMETRY_VERSION)
    events: list[NixlEvent] = []
    while True:
        raw = buf.pop()
        if raw is None:
            break
        events.append(NixlEvent(
            timestamp_us=raw.timestamp_us,
            category=raw.category,
            event_name=raw.event_name.decode("utf-8").rstrip("\x00"),
            value=raw.value,
        ))
    return events
```

- [ ] **Step 1.4: Run test to verify it passes**

```bash
cd examples/python && python -m pytest test_nixl_to_chakra.py::test_read_telemetry_events_returns_list_of_NixlEvent -v
```
Expected: `PASSED`


---

## Task 2: Group events into TransferRecord

Each NIXL transfer emits a run of up to 3 events in sequence in the ring buffer:
1. `agent_tx_bytes` or `agent_rx_bytes` (byte count)
2. `agent_xfer_post_time` (optional, post latency)
3. `agent_xfer_time` (total duration — anchor event)

Grouping rule: scan forward; when `agent_xfer_time` is seen, collect any `agent_tx_bytes`/`agent_rx_bytes` and `agent_xfer_post_time` events that appeared since the last anchor.

**Files:**
- Modify: `examples/python/nixl_to_chakra.py`
- Test: `examples/python/test_nixl_to_chakra.py`

- [ ] **Step 2.1: Write the failing test**

```python
# append to test_nixl_to_chakra.py

from nixl_to_chakra import group_transfer_records, TransferRecord

def test_group_transfer_records_single_tx():
    events = [
        NixlEvent(1_000_100, 1, "agent_tx_bytes",      640),
        NixlEvent(1_000_150, 5, "agent_xfer_post_time", 50),
        NixlEvent(1_000_300, 5, "agent_xfer_time",      200),
    ]
    records = group_transfer_records(events)
    assert len(records) == 1
    r = records[0]
    assert r.direction == "SEND"
    assert r.bytes == 640
    assert r.duration_us == 200
    assert r.post_us == 50
    assert r.start_us == 1_000_300 - 200  # timestamp_us - duration


def test_group_transfer_records_single_rx():
    events = [
        NixlEvent(2_000_100, 1, "agent_rx_bytes",      1024),
        NixlEvent(2_000_200, 5, "agent_xfer_time",      300),
    ]
    records = group_transfer_records(events)
    assert len(records) == 1
    assert records[0].direction == "RECV"
    assert records[0].bytes == 1024
    assert records[0].post_us is None


def test_group_transfer_records_multiple():
    events = [
        NixlEvent(1_000_100, 1, "agent_tx_bytes",      640),
        NixlEvent(1_000_300, 5, "agent_xfer_time",      200),
        NixlEvent(2_000_100, 1, "agent_tx_bytes",      1280),
        NixlEvent(2_000_400, 5, "agent_xfer_time",      250),
    ]
    records = group_transfer_records(events)
    assert len(records) == 2
    assert records[0].bytes == 640
    assert records[1].bytes == 1280


def test_group_transfer_records_ignores_non_transfer_events():
    events = [
        NixlEvent(500_000,   0, "agent_memory_registered",  4096),
        NixlEvent(1_000_100, 1, "agent_tx_bytes",           640),
        NixlEvent(1_000_300, 5, "agent_xfer_time",           200),
        NixlEvent(2_000_000, 0, "agent_memory_deregistered", 4096),
    ]
    records = group_transfer_records(events)
    assert len(records) == 1
    assert records[0].bytes == 640
```

- [ ] **Step 2.2: Run tests to verify they fail**

```bash
cd examples/python && python -m pytest test_nixl_to_chakra.py -k "group_transfer" -v
```
Expected: `ImportError` — `TransferRecord` and `group_transfer_records` not defined

- [ ] **Step 2.3: Implement `TransferRecord` and `group_transfer_records`**

Add to `nixl_to_chakra.py`, after the `read_telemetry_events` function:

```python
@dataclass
class TransferRecord:
    direction: str       # "SEND" or "RECV"
    bytes: int           # bytes transferred
    start_us: int        # absolute start (timestamp_us - duration_us)
    duration_us: int     # total transfer time in microseconds
    post_us: int | None  # time-to-post-to-backend, or None if not recorded


_BYTES_EVENTS = {"agent_tx_bytes", "agent_rx_bytes"}
_PERF_ANCHOR  = "agent_xfer_time"
_PERF_POST    = "agent_xfer_post_time"


def group_transfer_records(events: list[NixlEvent]) -> list[TransferRecord]:
    """Group a flat event list into per-transfer records.

    Events arrive in order: optional bytes event, optional post_time event,
    then the anchor xfer_time event.  Non-transfer events are skipped.
    """
    records: list[TransferRecord] = []
    pending_bytes: int | None = None
    pending_direction: str | None = None
    pending_post_us: int | None = None

    for ev in events:
        if ev.event_name in _BYTES_EVENTS:
            pending_bytes = ev.value
            pending_direction = "SEND" if ev.event_name == "agent_tx_bytes" else "RECV"
            pending_post_us = None

        elif ev.event_name == _PERF_POST:
            pending_post_us = ev.value

        elif ev.event_name == _PERF_ANCHOR:
            # emit a record only if we saw a bytes event for this transfer
            if pending_bytes is not None and pending_direction is not None:
                records.append(TransferRecord(
                    direction=pending_direction,
                    bytes=pending_bytes,
                    start_us=ev.timestamp_us - ev.value,
                    duration_us=ev.value,
                    post_us=pending_post_us,
                ))
            # reset pending state
            pending_bytes = None
            pending_direction = None
            pending_post_us = None

    return records
```

- [ ] **Step 2.4: Run tests to verify they pass**

```bash
cd examples/python && python -m pytest test_nixl_to_chakra.py -k "group_transfer" -v
```
Expected: all 4 tests `PASSED`


---

## Task 3: Convert TransferRecords to Chakra ET JSON

Chakra ET JSON schema (one file per agent/rank):

```json
{
  "schema_version": "0.0.4",
  "pid": 0,
  "nodes": [
    {
      "id": 1,
      "name": "nixl_transfer_0",
      "type": "COMM_SEND_NODE",
      "duration_micros": 200,
      "comm_size": 640,
      "comm_src": 0,
      "comm_dst": -1,
      "comm_tag": 0,
      "inputs": [],
      "outputs": [2],
      "start_us": 999900
    }
  ]
}
```

- Each node's `outputs` list contains the id of the next node (sequential ordering within the agent).
- `comm_src` = this agent's rank for SEND; -1 for RECV.
- `comm_dst` = -1 for SEND; this agent's rank for RECV.
- Cross-agent correlation (matching sender ↔ receiver) is a future enhancement.

**Files:**
- Modify: `examples/python/nixl_to_chakra.py`
- Test: `examples/python/test_nixl_to_chakra.py`

- [ ] **Step 3.1: Write the failing test**

```python
# append to test_nixl_to_chakra.py

from nixl_to_chakra import records_to_chakra_et

def test_records_to_chakra_et_send():
    records = [
        TransferRecord("SEND", bytes=640, start_us=1_000_100, duration_us=200, post_us=50),
    ]
    et = records_to_chakra_et(records, rank=0, agent_name="initiator")
    assert et["schema_version"] == "0.0.4"
    assert et["pid"] == 0
    nodes = et["nodes"]
    assert len(nodes) == 1
    n = nodes[0]
    assert n["type"] == "COMM_SEND_NODE"
    assert n["duration_micros"] == 200
    assert n["comm_size"] == 640
    assert n["comm_src"] == 0
    assert n["comm_dst"] == -1
    assert n["start_us"] == 1_000_100
    assert n["outputs"] == []   # last node has no successor


def test_records_to_chakra_et_recv():
    records = [
        TransferRecord("RECV", bytes=1024, start_us=2_000_000, duration_us=300, post_us=None),
    ]
    et = records_to_chakra_et(records, rank=1, agent_name="target")
    n = et["nodes"][0]
    assert n["type"] == "COMM_RECV_NODE"
    assert n["comm_src"] == -1
    assert n["comm_dst"] == 1


def test_records_to_chakra_et_sequential_deps():
    records = [
        TransferRecord("SEND", bytes=640,  start_us=1_000_000, duration_us=200, post_us=None),
        TransferRecord("SEND", bytes=1280, start_us=1_001_000, duration_us=250, post_us=None),
    ]
    et = records_to_chakra_et(records, rank=0, agent_name="initiator")
    assert et["nodes"][0]["outputs"] == [et["nodes"][1]["id"]]
    assert et["nodes"][1]["outputs"] == []
```

- [ ] **Step 3.2: Run tests to verify they fail**

```bash
cd examples/python && python -m pytest test_nixl_to_chakra.py -k "records_to_chakra" -v
```
Expected: `ImportError`

- [ ] **Step 3.3: Implement `records_to_chakra_et`**

Add to `nixl_to_chakra.py`:

```python
_CHAKRA_SCHEMA_VERSION = "0.0.4"
_COMM_SEND = "COMM_SEND_NODE"
_COMM_RECV = "COMM_RECV_NODE"


def records_to_chakra_et(
    records: list[TransferRecord],
    rank: int,
    agent_name: str,
) -> dict:
    """Produce a Chakra ET dict (JSON-serialisable) from a list of TransferRecords.

    Sequential transfers on the same agent are linked via 'outputs' edges.
    Cross-agent src/dst resolution is left for a future pass.
    """
    nodes = []
    for i, rec in enumerate(records):
        node_id = i + 1
        next_id = i + 2 if i + 1 < len(records) else None
        nodes.append({
            "id": node_id,
            "name": f"nixl_transfer_{i}",
            "type": _COMM_SEND if rec.direction == "SEND" else _COMM_RECV,
            "duration_micros": rec.duration_us,
            "comm_size": rec.bytes,
            "comm_src": rank if rec.direction == "SEND" else -1,
            "comm_dst": -1 if rec.direction == "SEND" else rank,
            "comm_tag": 0,
            "inputs": [],
            "outputs": [next_id] if next_id else [],
            "start_us": rec.start_us,
            "post_us": rec.post_us,
        })
    return {
        "schema_version": _CHAKRA_SCHEMA_VERSION,
        "pid": rank,
        "agent_name": agent_name,
        "nodes": nodes,
    }
```

- [ ] **Step 3.4: Run tests to verify they pass**

```bash
cd examples/python && python -m pytest test_nixl_to_chakra.py -k "records_to_chakra" -v
```
Expected: all 3 tests `PASSED`


---

## Task 4: Wire up the CLI — process a directory of agent files

**Files:**
- Modify: `examples/python/nixl_to_chakra.py`
- Test: `examples/python/test_nixl_to_chakra.py`

- [ ] **Step 4.1: Write the failing test**

```python
# append to test_nixl_to_chakra.py
import json
from pathlib import Path
from nixl_to_chakra import convert_telemetry_dir

def test_convert_telemetry_dir(tmp_path):
    # build two synthetic ring buffer files in a temp dir
    for agent_name, direction, byte_count in [
        ("initiator", "agent_tx_bytes", 640),
        ("target",    "agent_rx_bytes", 640),
    ]:
        events = [
            {"timestamp_us": 1_001_000, "category": 1,
             "event_name": direction,       "value": byte_count},
            {"timestamp_us": 1_001_200, "category": 5,
             "event_name": "agent_xfer_time", "value": 200},
        ]
        path = make_ring_buffer_file(events)
        # rename to agent_name in tmp_path
        import shutil
        shutil.move(path, tmp_path / agent_name)

    output_dir = tmp_path / "out"
    output_dir.mkdir()
    convert_telemetry_dir(str(tmp_path), str(output_dir))

    files = sorted(output_dir.glob("*.json"))
    assert len(files) == 2

    names = {f.stem for f in files}
    assert names == {"initiator", "target"}

    # initiator should be rank 0 (sorted alphabetically)
    initiator_et = json.loads((output_dir / "initiator.json").read_text())
    assert initiator_et["pid"] == 0
    assert initiator_et["nodes"][0]["type"] == "COMM_SEND_NODE"

    target_et = json.loads((output_dir / "target.json").read_text())
    assert target_et["pid"] == 1
    assert target_et["nodes"][0]["type"] == "COMM_RECV_NODE"
```

- [ ] **Step 4.2: Run test to verify it fails**

```bash
cd examples/python && python -m pytest test_nixl_to_chakra.py::test_convert_telemetry_dir -v
```
Expected: `ImportError`

- [ ] **Step 4.3: Implement `convert_telemetry_dir` and `main`**

Add to `nixl_to_chakra.py`:

```python
def convert_telemetry_dir(telemetry_dir: str, output_dir: str) -> None:
    """Process every file in telemetry_dir as an agent ring buffer.

    Writes one <agent_name>.json Chakra ET file per agent to output_dir.
    Agents are assigned ranks by sorted agent name (alphabetical).
    """
    agent_files = sorted(
        p for p in Path(telemetry_dir).iterdir() if p.is_file()
    )
    Path(output_dir).mkdir(parents=True, exist_ok=True)

    for rank, agent_path in enumerate(agent_files):
        agent_name = agent_path.name
        try:
            events = read_telemetry_events(str(agent_path))
        except Exception as exc:
            print(f"[warn] skipping {agent_name}: {exc}", file=sys.stderr)
            continue

        records = group_transfer_records(events)
        et = records_to_chakra_et(records, rank=rank, agent_name=agent_name)

        out_path = Path(output_dir) / f"{agent_name}.json"
        out_path.write_text(json.dumps(et, indent=2))
        print(f"[ok] {agent_name} (rank {rank}): {len(records)} transfer(s) → {out_path}")


def main() -> int:
    parser = argparse.ArgumentParser(
        description="Convert NIXL telemetry ring-buffer files to Chakra ET JSON"
    )
    parser.add_argument(
        "--telemetry_dir", required=True,
        help="Directory containing NIXL telemetry files (one per agent)"
    )
    parser.add_argument(
        "--output_dir", required=True,
        help="Directory to write Chakra ET JSON files"
    )
    args = parser.parse_args()
    convert_telemetry_dir(args.telemetry_dir, args.output_dir)
    return 0


if __name__ == "__main__":
    sys.exit(main())
```

- [ ] **Step 4.4: Run all tests**

```bash
cd examples/python && python -m pytest test_nixl_to_chakra.py -v
```
Expected: all tests `PASSED`


---

## Verification (end-to-end with basic_two_peers)

Run the full pipeline from the repo root with the venv activated:

```bash
source .venv/bin/activate
export NIXL_TELEMETRY_ENABLE=true
export NIXL_TELEMETRY_DIR=/tmp/nixl_telemetry/basic_two_peers
mkdir -p $NIXL_TELEMETRY_DIR

# Run the two peers
python3 examples/python/basic_two_peers.py --mode target --ip 127.0.0.1 --port 5555 &
python3 examples/python/basic_two_peers.py --mode initiator --ip 127.0.0.1 --port 5555
wait

# Check files were created
ls -la $NIXL_TELEMETRY_DIR  # should show: initiator  target

# Convert to Chakra ET JSON
python3 examples/python/nixl_to_chakra.py \
    --telemetry_dir $NIXL_TELEMETRY_DIR \
    --output_dir /tmp/nixl_chakra_traces

# Inspect output
cat /tmp/nixl_chakra_traces/initiator.json
cat /tmp/nixl_chakra_traces/target.json
```

**Expected output snippet for `initiator.json`:**

```json
{
  "schema_version": "0.0.4",
  "pid": 0,
  "agent_name": "initiator",
  "nodes": [
    {
      "id": 1,
      "name": "nixl_transfer_0",
      "type": "COMM_RECV_NODE",
      "duration_micros": <non-zero>,
      "comm_size": 2560,
      "comm_src": -1,
      "comm_dst": 0,
      ...
    }
  ]
}
```

(Initiator does a `READ`, so its events are `agent_rx_bytes` → `COMM_RECV_NODE`. Target does `agent_tx_bytes` → `COMM_SEND_NODE`.)

---

## Notes / Future Work

- **Cross-agent correlation**: Match SEND nodes on rank A with RECV nodes on rank B by correlating byte count + timestamp proximity. This enables accurate `comm_src`/`comm_dst` without requiring process coordination.
- **Live mode**: Use `agent.get_xfer_telemetry(handle)` in instrumented code for richer per-handle data (`startTime`, `descCount`) instead of ring-buffer parsing.
- **Chakra protobuf**: When `pip install chakra` is available, replace the JSON output with `ETWriter` calls using the `et_def.proto` schema (`Node`, `NodeType.COMM_SEND_NODE`, etc.).
- **Memory nodes**: `agent_memory_registered` / `agent_memory_deregistered` events can be converted to `MEM_ALLOC_NODE` / `MEM_FREE_NODE` Chakra nodes in a follow-on task.
