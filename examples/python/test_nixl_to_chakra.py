#!/usr/bin/env python3

# SPDX-FileCopyrightText: Copyright (c) 2025-2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
# SPDX-License-Identifier: Apache-2.0

import ctypes
import json
import mmap
import os
import shutil
import sys
import tempfile
from pathlib import Path

try:
    import pytest
except ImportError:
    pytest = None  # type: ignore

sys.path.insert(0, str(Path(__file__).parent))
from nixl_to_chakra import (
    NixlEvent,
    TransferRecord,
    convert_telemetry_dir,
    group_transfer_records,
    read_telemetry_events,
    records_to_chakra_et,
)

# ---------------------------------------------------------------------------
# Helpers: synthetic ring-buffer file builder
# ---------------------------------------------------------------------------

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
    capacity = 64  # power of two >= len(events)
    header_size = ctypes.sizeof(_Header)
    event_size = ctypes.sizeof(_Event)
    total_size = header_size + event_size * capacity

    tmp = tempfile.NamedTemporaryFile(delete=False)
    tmp.write(b"\x00" * total_size)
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
    # Release ctypes views before closing the mmap
    del header
    del data
    mm.close()
    os.close(fd)
    return tmp.name


# ---------------------------------------------------------------------------
# Task 1: read_telemetry_events
# ---------------------------------------------------------------------------


def test_read_telemetry_events_returns_list_of_NixlEvent():
    path = make_ring_buffer_file(
        [
            {"timestamp_us": 1_000_100, "category": 1, "event_name": "agent_tx_bytes", "value": 640},
            {"timestamp_us": 1_000_200, "category": 5, "event_name": "agent_xfer_post_time", "value": 50},
            {"timestamp_us": 1_000_300, "category": 5, "event_name": "agent_xfer_time", "value": 200},
        ]
    )
    try:
        events = read_telemetry_events(path)
        assert len(events) == 3
        assert events[0].event_name == "agent_tx_bytes"
        assert events[0].value == 640
        assert events[1].event_name == "agent_xfer_post_time"
        assert events[2].event_name == "agent_xfer_time"
    finally:
        os.unlink(path)


def test_read_telemetry_events_empty_buffer():
    path = make_ring_buffer_file([])
    try:
        events = read_telemetry_events(path)
        assert events == []
    finally:
        os.unlink(path)


# ---------------------------------------------------------------------------
# Task 2: group_transfer_records
# ---------------------------------------------------------------------------


def test_group_transfer_records_single_tx():
    events = [
        NixlEvent(1_000_100, 1, "agent_tx_bytes", 640),
        NixlEvent(1_000_150, 5, "agent_xfer_post_time", 50),
        NixlEvent(1_000_300, 5, "agent_xfer_time", 200),
    ]
    records = group_transfer_records(events)
    assert len(records) == 1
    r = records[0]
    assert r.direction == "SEND"
    assert r.bytes == 640
    assert r.duration_us == 200
    assert r.post_us == 50
    assert r.start_us == 1_000_300 - 200


def test_group_transfer_records_single_rx():
    events = [
        NixlEvent(2_000_100, 1, "agent_rx_bytes", 1024),
        NixlEvent(2_000_200, 5, "agent_xfer_time", 300),
    ]
    records = group_transfer_records(events)
    assert len(records) == 1
    assert records[0].direction == "RECV"
    assert records[0].bytes == 1024
    assert records[0].post_us is None


def test_group_transfer_records_multiple():
    events = [
        NixlEvent(1_000_100, 1, "agent_tx_bytes", 640),
        NixlEvent(1_000_300, 5, "agent_xfer_time", 200),
        NixlEvent(2_000_100, 1, "agent_tx_bytes", 1280),
        NixlEvent(2_000_400, 5, "agent_xfer_time", 250),
    ]
    records = group_transfer_records(events)
    assert len(records) == 2
    assert records[0].bytes == 640
    assert records[1].bytes == 1280


def test_group_transfer_records_ignores_non_transfer_events():
    events = [
        NixlEvent(500_000, 0, "agent_memory_registered", 4096),
        NixlEvent(1_000_100, 1, "agent_tx_bytes", 640),
        NixlEvent(1_000_300, 5, "agent_xfer_time", 200),
        NixlEvent(2_000_000, 0, "agent_memory_deregistered", 4096),
    ]
    records = group_transfer_records(events)
    assert len(records) == 1
    assert records[0].bytes == 640


def test_group_transfer_records_real_order():
    """Real NIXL order: xfer_post_time → xfer_time → rx_bytes → rx_requests_num."""
    events = [
        NixlEvent(1_000_150, 5, "agent_xfer_post_time", 845),
        NixlEvent(1_000_200, 5, "agent_xfer_time",      845),
        NixlEvent(1_000_201, 1, "agent_rx_bytes",       640),
        NixlEvent(1_000_201, 1, "agent_rx_requests_num", 1),
    ]
    records = group_transfer_records(events)
    assert len(records) == 1
    r = records[0]
    assert r.direction == "RECV"
    assert r.bytes == 640
    assert r.duration_us == 845
    assert r.post_us == 845
    assert r.start_us == 1_000_200 - 845


def test_group_transfer_records_xfer_time_without_bytes_is_skipped():
    # xfer_time without a preceding bytes event should be ignored
    events = [
        NixlEvent(1_000_300, 5, "agent_xfer_time", 200),
        NixlEvent(2_000_100, 1, "agent_tx_bytes", 640),
        NixlEvent(2_000_400, 5, "agent_xfer_time", 250),
    ]
    records = group_transfer_records(events)
    assert len(records) == 1
    assert records[0].bytes == 640


# ---------------------------------------------------------------------------
# Task 3: records_to_chakra_et
# ---------------------------------------------------------------------------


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
    assert n["outputs"] == []  # last node has no successor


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
        TransferRecord("SEND", bytes=640, start_us=1_000_000, duration_us=200, post_us=None),
        TransferRecord("SEND", bytes=1280, start_us=1_001_000, duration_us=250, post_us=None),
    ]
    et = records_to_chakra_et(records, rank=0, agent_name="initiator")
    assert et["nodes"][0]["outputs"] == [et["nodes"][1]["id"]]
    assert et["nodes"][1]["outputs"] == []


def test_records_to_chakra_et_empty():
    et = records_to_chakra_et([], rank=0, agent_name="idle_agent")
    assert et["nodes"] == []
    assert et["pid"] == 0


# ---------------------------------------------------------------------------
# Task 4: convert_telemetry_dir
# ---------------------------------------------------------------------------


def test_convert_telemetry_dir(tmp_path):
    for agent_name, direction, byte_count in [
        ("initiator", "agent_tx_bytes", 640),
        ("target", "agent_rx_bytes", 640),
    ]:
        events = [
            {"timestamp_us": 1_001_000, "category": 1, "event_name": direction, "value": byte_count},
            {"timestamp_us": 1_001_200, "category": 5, "event_name": "agent_xfer_time", "value": 200},
        ]
        path = make_ring_buffer_file(events)
        shutil.move(path, tmp_path / agent_name)

    output_dir = tmp_path / "out"
    output_dir.mkdir()
    convert_telemetry_dir(str(tmp_path), str(output_dir))

    files = sorted(output_dir.glob("*.json"))
    assert len(files) == 2

    names = {f.stem for f in files}
    assert names == {"initiator", "target"}

    # initiator is rank 0 (alphabetically first)
    initiator_et = json.loads((output_dir / "initiator.json").read_text())
    assert initiator_et["pid"] == 0
    assert initiator_et["nodes"][0]["type"] == "COMM_SEND_NODE"

    target_et = json.loads((output_dir / "target.json").read_text())
    assert target_et["pid"] == 1
    assert target_et["nodes"][0]["type"] == "COMM_RECV_NODE"
