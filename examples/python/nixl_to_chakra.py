#!/usr/bin/env python3

# SPDX-FileCopyrightText: Copyright (c) 2025-2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
# SPDX-License-Identifier: Apache-2.0
#
# Licensed under the Apache License, Version 2.0 (the "License");
# you may not use this file except in compliance with the License.
# You may obtain a copy of the License at
#
# http://www.apache.org/licenses/LICENSE-2.0
#
# Unless required by applicable law or agreed to in writing, software
# distributed under the License is distributed on an "AS IS" BASIS,
# WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# See the License for the specific language governing permissions and
# limitations under the License.

"""
nixl_to_chakra.py — convert NIXL telemetry ring-buffer files to Chakra ET JSON.

Each NIXL agent writes one telemetry file to $NIXL_TELEMETRY_DIR/<agent_name>
when NIXL_TELEMETRY_ENABLE=true.  This script reads all agent files in a
directory and emits one Chakra ET JSON file per agent.

Usage:
    python3 examples/python/nixl_to_chakra.py \\
        --telemetry_dir /tmp/nixl_telemetry/basic_two_peers \\
        --output_dir    /tmp/nixl_chakra_traces

Output: one <agent_name>.json file per agent in output_dir.

The JSON schema mirrors Chakra ET 0.0.4 and can be converted to the
official protobuf format once the `chakra` Python package is available.
"""

import argparse
import json
import sys
from dataclasses import dataclass
from pathlib import Path

# Reuse ring-buffer machinery already present in the repo
sys.path.insert(0, str(Path(__file__).parent))
from telemetry_reader import SharedRingBuffer, TELEMETRY_VERSION

# ---------------------------------------------------------------------------
# Data types
# ---------------------------------------------------------------------------


@dataclass
class NixlEvent:
    """A single decoded NIXL telemetry event."""

    timestamp_us: int  # microseconds since epoch — recorded *after* completion
    category: int      # NIXL_TELEMETRY_* constant (0-7)
    event_name: str    # decoded, null-stripped name (max 32 chars)
    value: int         # meaning depends on event_name


@dataclass
class TransferRecord:
    """Per-transfer summary derived from a group of NIXL telemetry events."""

    direction: str       # "SEND" (agent_tx_bytes) or "RECV" (agent_rx_bytes)
    bytes: int           # bytes transferred in this request
    start_us: int        # absolute start time = timestamp_us - duration_us
    duration_us: int     # transfer time start-to-complete (microseconds)
    post_us: int | None  # time-to-post-to-backend (us), or None if not recorded


# ---------------------------------------------------------------------------
# Task 1: parse ring-buffer file
# ---------------------------------------------------------------------------


def read_telemetry_events(file_path: str) -> list[NixlEvent]:
    """Drain all events from a NIXL ring-buffer file and return them in order.

    Args:
        file_path: Path to the NIXL telemetry file (one per agent).

    Returns:
        List of NixlEvent in ring-buffer order (oldest first).
    """
    buf = SharedRingBuffer(file_path, version=TELEMETRY_VERSION)
    events: list[NixlEvent] = []
    while True:
        raw = buf.pop()
        if raw is None:
            break
        events.append(
            NixlEvent(
                timestamp_us=raw.timestamp_us,
                category=raw.category,
                event_name=raw.event_name.decode("utf-8").rstrip("\x00"),
                value=raw.value,
            )
        )
    return events


# ---------------------------------------------------------------------------
# Task 2: group events into per-transfer records
# ---------------------------------------------------------------------------

_BYTES_EVENTS = {"agent_tx_bytes", "agent_rx_bytes"}
_PERF_ANCHOR = "agent_xfer_time"
_PERF_POST = "agent_xfer_post_time"


def group_transfer_records(events: list[NixlEvent]) -> list[TransferRecord]:
    """Group a flat event list into per-transfer records.

    NIXL emits these events for each transfer (observed order on real hardware):
      1. agent_xfer_post_time  (optional, post latency)
      2. agent_xfer_time       (total duration)
      3. agent_rx_bytes / agent_tx_bytes  (byte count)
      4. agent_rx_requests_num / agent_tx_requests_num  (ignored)

    The bytes event may arrive before or after agent_xfer_time depending on
    the NIXL version / transport.  This function handles both orderings by
    accumulating pending state and emitting a record as soon as both the
    duration (agent_xfer_time) and byte count are available.

    Non-transfer events (MEMORY, CONNECTION, etc.) are silently skipped.

    Args:
        events: Flat list of NixlEvent in emission order.

    Returns:
        List of TransferRecord, one per completed transfer.
    """
    records: list[TransferRecord] = []

    # Accumulate state for the in-flight transfer group.
    # We emit and reset as soon as both duration and bytes are known.
    pending: dict = {}

    def _try_emit() -> None:
        if "duration_us" in pending and "bytes" in pending:
            records.append(
                TransferRecord(
                    direction=pending["direction"],
                    bytes=pending["bytes"],
                    start_us=pending["anchor_ts"] - pending["duration_us"],
                    duration_us=pending["duration_us"],
                    post_us=pending.get("post_us"),
                )
            )
            pending.clear()

    for ev in events:
        if ev.event_name == _PERF_POST:
            pending["post_us"] = ev.value

        elif ev.event_name == _PERF_ANCHOR:
            pending["duration_us"] = ev.value
            pending["anchor_ts"] = ev.timestamp_us
            _try_emit()

        elif ev.event_name in _BYTES_EVENTS:
            pending["bytes"] = ev.value
            pending["direction"] = "SEND" if ev.event_name == "agent_tx_bytes" else "RECV"
            _try_emit()

    return records


# ---------------------------------------------------------------------------
# Task 3: convert records to Chakra ET JSON
# ---------------------------------------------------------------------------

_CHAKRA_SCHEMA_VERSION = "0.0.4"
_COMM_SEND = "COMM_SEND_NODE"
_COMM_RECV = "COMM_RECV_NODE"


def records_to_chakra_et(
    records: list[TransferRecord],
    rank: int,
    agent_name: str,
) -> dict:
    """Produce a Chakra ET dict (JSON-serialisable) from a list of TransferRecords.

    Sequential transfers within the same agent are linked via 'outputs' edges
    to express the happens-before relationship.

    Cross-agent src/dst resolution (matching a SEND on rank A to a RECV on
    rank B) is left for a future post-processing pass; for now unknown peers
    are represented as -1.

    Args:
        records:    Transfer records for one agent.
        rank:       Integer rank assigned to this agent (sorted alphabetically).
        agent_name: Human-readable agent name (stored in the output for reference).

    Returns:
        Dict that can be serialised with json.dumps().
    """
    nodes = []
    for i, rec in enumerate(records):
        node_id = i + 1
        next_id = i + 2 if i + 1 < len(records) else None
        nodes.append(
            {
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
            }
        )
    return {
        "schema_version": _CHAKRA_SCHEMA_VERSION,
        "pid": rank,
        "agent_name": agent_name,
        "nodes": nodes,
    }


# ---------------------------------------------------------------------------
# Task 4: CLI — process a directory of agent telemetry files
# ---------------------------------------------------------------------------


def convert_telemetry_dir(telemetry_dir: str, output_dir: str) -> None:
    """Process every file in telemetry_dir as a NIXL agent ring buffer.

    Writes one <agent_name>.json Chakra ET file per agent to output_dir.
    Agents are assigned ranks by sorted (alphabetical) agent name so that
    rank assignment is deterministic across runs.

    Files that cannot be parsed as ring buffers are skipped with a warning.

    Args:
        telemetry_dir: Directory containing NIXL telemetry files (one per agent).
        output_dir:    Directory to write Chakra ET JSON files into (created if needed).
    """
    agent_files = sorted(p for p in Path(telemetry_dir).iterdir() if p.is_file())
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
        print(f"[ok] {agent_name} (rank {rank}): {len(records)} transfer(s) -> {out_path}")


def main() -> int:
    parser = argparse.ArgumentParser(
        description="Convert NIXL telemetry ring-buffer files to Chakra ET JSON"
    )
    parser.add_argument(
        "--telemetry_dir",
        required=True,
        help="Directory containing NIXL telemetry files (one per agent)",
    )
    parser.add_argument(
        "--output_dir",
        required=True,
        help="Directory to write Chakra ET JSON files",
    )
    args = parser.parse_args()
    convert_telemetry_dir(args.telemetry_dir, args.output_dir)
    return 0


if __name__ == "__main__":
    sys.exit(main())
