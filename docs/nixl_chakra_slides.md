---
marp: true
theme: default
paginate: true
style: |
  @import url('https://fonts.googleapis.com/css2?family=Outfit:wght@400;600;700;800&family=Raleway:wght@100;200;300&display=swap');

  :root {
    --accent: #00c8a0;
    --accent2: #3b82f6;
    --dark: #000;
    --card: #080808;
    --border: #181818;
    --body: #999;
    --light: #fff;
  }

  section {
    background: var(--dark);
    color: var(--light);
    font-family: 'Raleway', sans-serif;
    font-weight: 200;
    padding: 52px 72px;
    line-height: 1.6;
  }

  h1 {
    font-family: 'Outfit';
    font-weight: 800;
    font-size: 2.8em;
    color: var(--light);
    letter-spacing: -0.02em;
    line-height: 1.05;
    margin: 0 0 6px;
  }

  h2 {
    font-family: 'Raleway';
    font-weight: 100;
    font-size: 1.15em;
    color: #555;
    margin: 0 0 28px;
  }

  h3 {
    font-family: 'Outfit';
    font-weight: 600;
    font-size: 0.58em;
    color: var(--accent);
    text-transform: uppercase;
    letter-spacing: 0.22em;
    margin: 0 0 6px;
  }

  strong { color: var(--accent); font-weight: 300; }

  code {
    font-family: 'Fira Code', monospace;
    background: #0d0d0d;
    border: 1px solid #1a1a1a;
    border-radius: 4px;
    padding: 1px 6px;
    font-size: 0.82em;
    color: var(--accent);
  }

  pre {
    background: #050505;
    border: 1px solid #1a1a1a;
    border-radius: 10px;
    padding: 18px 22px;
    font-size: 0.6em;
    line-height: 1.75;
  }

  pre code {
    background: none;
    border: none;
    padding: 0;
    color: #ccc;
  }

  section::after {
    font-family: 'Outfit';
    font-size: 0.5em;
    color: #1a1a1a;
  }

  section.lead {
    display: flex;
    flex-direction: column;
    justify-content: center;
    background: radial-gradient(ellipse at 80% 50%, #001f18 0%, #000 65%);
  }

  section.lead h1 { font-size: 3.4em; }
  section.lead h2 { color: #444; }

  table {
    width: 100%;
    border-collapse: separate;
    border-spacing: 0 4px;
    font-size: 0.72em;
  }
  table th {
    background: #0d0d0d;
    color: var(--accent);
    font-family: 'Outfit';
    font-weight: 600;
    text-transform: uppercase;
    letter-spacing: 0.1em;
    font-size: 0.8em;
    padding: 10px 16px;
    border-bottom: 1px solid #1a1a1a;
    text-align: left;
  }
  table td {
    background: var(--card);
    color: var(--body);
    padding: 10px 16px;
    font-weight: 200;
  }
---

<!-- _class: lead -->

### MLCommons Chakra · NIXL

# Building Execution Traces<br>for NIXL Transfers

## Observing KV-cache movement across VRAM · DRAM · Storage<br>in distributed inference

<div style="display:flex; gap:12px; margin-top:40px;">
  <div style="background:#0d0d0d; border:1px solid #1a1a1a; border-radius:8px; padding:8px 18px; font-family:'Outfit'; font-size:0.62em; font-weight:600; color:var(--accent); letter-spacing:0.1em;">NIXL TELEMETRY API</div>
  <div style="background:#0d0d0d; border:1px solid #1a1a1a; border-radius:8px; padding:8px 18px; font-family:'Outfit'; font-size:0.62em; font-weight:600; color:#3b82f6; letter-spacing:0.1em;">CHAKRA ET 0.0.4</div>
  <div style="background:#0d0d0d; border:1px solid #1a1a1a; border-radius:8px; padding:8px 18px; font-family:'Outfit'; font-size:0.62em; font-weight:600; color:#555; letter-spacing:0.1em;">PROTOTYPE</div>
</div>

---

### 01 · Introduction

# What is NIXL?

## NVIDIA Inference Transfer Library — low-latency KV-cache movement for distributed LLM inference

<div style="display:flex; gap:16px; margin-top:8px;">

  <div style="flex:1; background:var(--card); border:1px solid var(--border); border-top:2px solid var(--accent); border-radius:12px; padding:22px 18px;">
    <div style="font-family:'Outfit'; font-weight:600; font-size:0.8em; color:#fff; margin-bottom:8px;">Multi-Backend Transport</div>
    <div style="font-size:0.7em; color:var(--body); line-height:1.7;">UCX · GDS · GDS-MT · Object Storage. Pluggable architecture covering every memory tier.</div>
  </div>

  <div style="flex:1; background:var(--card); border:1px solid var(--border); border-top:2px solid #3b82f6; border-radius:12px; padding:22px 18px;">
    <div style="font-family:'Outfit'; font-weight:600; font-size:0.8em; color:#fff; margin-bottom:8px;">Disaggregated Prefill</div>
    <div style="font-size:0.7em; color:var(--body); line-height:1.7;">Moves KV-cache tensors between prefill and decode nodes. Core building block for Dynamo &amp; vLLM P/D.</div>
  </div>

  <div style="flex:1; background:var(--card); border:1px solid var(--border); border-top:2px solid #f5a623; border-radius:12px; padding:22px 18px;">
    <div style="font-family:'Outfit'; font-weight:600; font-size:0.8em; color:#fff; margin-bottom:8px;">Built-in Telemetry</div>
    <div style="font-size:0.7em; color:var(--body); line-height:1.7;">Shared-memory ring buffer captures transfer events at microsecond precision with minimal overhead.</div>
  </div>

</div>

<div style="margin-top:18px; background:#050505; border:1px solid #1a1a1a; border-radius:8px; padding:12px 20px; font-size:0.68em; color:#555; font-family:'Outfit';">
  <span style="color:var(--accent);">Used in production:</span> &nbsp; NVIDIA Dynamo &nbsp;·&nbsp; vLLM disaggregated prefill &nbsp;·&nbsp; Multi-node GPU clusters
</div>

---

### 02 · Background

# Chakra Execution Traces

## An MLCommons standard for capturing compute & communication workload graphs

<div style="display:flex; gap:24px; margin-top:8px;">

<div style="flex:1.2;">

<div style="font-size:0.75em; color:var(--body); margin-bottom:18px; line-height:1.7;">
Chakra defines an <strong>Execution Trace (ET)</strong> — a directed acyclic graph of operations captured during a run. Each node encodes timing, size, and dependencies.
</div>

<div style="display:flex; flex-direction:column; gap:6px;">
  <div style="background:var(--card); border:1px solid var(--border); border-left:3px solid var(--accent); border-radius:6px; padding:10px 14px; display:flex; justify-content:space-between;">
    <span style="font-family:'Outfit'; font-weight:600; font-size:0.72em;">COMM_SEND_NODE</span>
    <span style="font-size:0.65em; color:var(--body);">Outbound data transfer</span>
  </div>
  <div style="background:var(--card); border:1px solid var(--border); border-left:3px solid #3b82f6; border-radius:6px; padding:10px 14px; display:flex; justify-content:space-between;">
    <span style="font-family:'Outfit'; font-weight:600; font-size:0.72em;">COMM_RECV_NODE</span>
    <span style="font-size:0.65em; color:var(--body);">Inbound data transfer</span>
  </div>
  <div style="background:var(--card); border:1px solid var(--border); border-left:3px solid #f5a623; border-radius:6px; padding:10px 14px; display:flex; justify-content:space-between;">
    <span style="font-family:'Outfit'; font-weight:600; font-size:0.72em;">MEM_ALLOC_NODE</span>
    <span style="font-size:0.65em; color:var(--body);">Memory registration</span>
  </div>
  <div style="background:var(--card); border:1px solid var(--border); border-left:3px solid #444; border-radius:6px; padding:10px 14px; display:flex; justify-content:space-between;">
    <span style="font-family:'Outfit'; font-weight:600; font-size:0.72em;">COMP_NODE</span>
    <span style="font-size:0.65em; color:var(--body);">Compute operation</span>
  </div>
</div>

</div>

<div style="flex:1;">

<div style="font-size:0.68em; color:#444; font-family:'Outfit'; font-weight:600; text-transform:uppercase; letter-spacing:0.1em; margin-bottom:12px;">What a trace enables</div>

<div style="display:flex; flex-direction:column; gap:10px; font-size:0.72em; color:var(--body); line-height:1.6;">
  <div>✓ &nbsp; Replay workloads in simulation</div>
  <div>✓ &nbsp; Find critical-path bottlenecks</div>
  <div>✓ &nbsp; Compare hardware configurations</div>
  <div>✓ &nbsp; Profile comms independently of compute</div>
  <div>✓ &nbsp; Share traces across orgs (no model weights)</div>
</div>

<div style="margin-top:20px; background:#050505; border:1px solid #1a1a1a; border-radius:8px; padding:12px 16px;">
  <div style="font-size:0.6em; color:#444; font-family:'Outfit'; font-weight:600; text-transform:uppercase; letter-spacing:0.1em; margin-bottom:4px;">Schema</div>
  <div style="font-size:0.68em; color:var(--body);">Protobuf ET v0.0.4 &nbsp;·&nbsp; JSON-compatible &nbsp;·&nbsp; One file per rank</div>
</div>

</div>
</div>

---

### 03 · Motivation

# KV-Cache Is Moving — We Need to See Where

## Disaggregated inference scatters KV-cache across the full memory hierarchy

<div style="display:flex; gap:0; margin-top:28px; align-items:stretch;">

  <div style="flex:1; background:#001f18; border:1px solid #00c8a040; border-radius:12px 0 0 12px; padding:24px 20px; text-align:center;">
    <div style="font-family:'Outfit'; font-weight:700; font-size:0.85em; color:var(--accent); margin-bottom:8px;">Prefill Node</div>
    <div style="background:#000; border:1px solid #00c8a030; border-radius:8px; padding:8px; margin-bottom:8px; font-size:0.65em; color:var(--accent);">GPU VRAM (HBM)</div>
    <div style="font-size:0.62em; color:#555; line-height:1.6;">KV-cache tensors<br>generated here</div>
  </div>

  <div style="display:flex; align-items:center; padding:0 8px; color:#00c8a0; font-size:1.4em;">→</div>

  <div style="flex:1; background:#00101a; border:1px solid #3b82f640; border-radius:0; padding:24px 20px; text-align:center;">
    <div style="font-family:'Outfit'; font-weight:700; font-size:0.85em; color:#3b82f6; margin-bottom:8px;">Decode Node</div>
    <div style="background:#000; border:1px solid #3b82f630; border-radius:8px; padding:8px; margin-bottom:8px; font-size:0.65em; color:#3b82f6;">GPU VRAM → DRAM</div>
    <div style="font-size:0.62em; color:#555; line-height:1.6;">Receives cache;<br>evicts to host DRAM</div>
  </div>

  <div style="display:flex; align-items:center; padding:0 8px; color:#f5a623; font-size:1.4em;">→</div>

  <div style="flex:1; background:#100a00; border:1px solid #f5a62340; border-radius:0; padding:24px 20px; text-align:center;">
    <div style="font-family:'Outfit'; font-weight:700; font-size:0.85em; color:#f5a623; margin-bottom:8px;">Storage Tier</div>
    <div style="background:#000; border:1px solid #f5a62330; border-radius:8px; padding:8px; margin-bottom:8px; font-size:0.65em; color:#f5a623;">NVMe / GDS</div>
    <div style="font-size:0.62em; color:#555; line-height:1.6;">Long-horizon KV<br>spilled to disk</div>
  </div>

  <div style="display:flex; align-items:center; padding:0 8px; color:#a78bfa; font-size:1.4em;">→</div>

  <div style="flex:1; background:#0a0014; border:1px solid #a78bfa40; border-radius:0 12px 12px 0; padding:24px 20px; text-align:center;">
    <div style="font-family:'Outfit'; font-weight:700; font-size:0.85em; color:#a78bfa; margin-bottom:8px;">Remote Node</div>
    <div style="background:#000; border:1px solid #a78bfa30; border-radius:8px; padding:8px; margin-bottom:8px; font-size:0.65em; color:#a78bfa;">OBJ / Block Store</div>
    <div style="font-size:0.62em; color:#555; line-height:1.6;">Prefetch for<br>future decode</div>
  </div>

</div>

<div style="margin-top:20px; background:#120000; border:1px solid #ef444440; border-radius:8px; padding:12px 20px; font-size:0.7em; color:#ef4444; text-align:center; font-family:'Outfit'; font-weight:600; letter-spacing:0.05em;">
  No unified observability across these tiers today — each transfer is invisible to standard profilers
</div>

---

### 04 · Implementation

# Telemetry API Pipeline

## Three steps from NIXL ring buffer to Chakra execution trace

<div style="display:flex; gap:0; margin-top:20px; align-items:stretch;">

  <div style="flex:1; background:var(--card); border:1px solid var(--border); border-top:2px solid var(--accent); border-radius:12px 0 0 12px; padding:24px 18px;">
    <div style="font-family:'Outfit'; font-weight:600; font-size:0.6em; color:var(--accent); text-transform:uppercase; letter-spacing:0.15em; margin-bottom:10px;">Step 1 · Capture</div>
    <div style="font-family:'Outfit'; font-weight:600; font-size:0.78em; color:#fff; margin-bottom:10px;">Enable NIXL Telemetry</div>
    <div style="font-size:0.65em; color:var(--body); line-height:1.8;">
      <code>NIXL_TELEMETRY_ENABLE=true</code><br>
      <code>NIXL_TELEMETRY_DIR=/tmp/traces</code><br><br>
      One mmap'd ring buffer file written per agent. Microsecond timestamps.
    </div>
  </div>

  <div style="display:flex; align-items:center; padding:0 6px; color:var(--accent); font-size:1.6em;">›</div>

  <div style="flex:1; background:var(--card); border:1px solid var(--border); border-top:2px solid #3b82f6; border-radius:0; padding:24px 18px;">
    <div style="font-family:'Outfit'; font-weight:600; font-size:0.6em; color:#3b82f6; text-transform:uppercase; letter-spacing:0.15em; margin-bottom:10px;">Step 2 · Convert</div>
    <div style="font-family:'Outfit'; font-weight:600; font-size:0.78em; color:#fff; margin-bottom:10px;">nixl_to_chakra.py</div>
    <div style="font-size:0.65em; color:var(--body); line-height:1.8;">
      Parse events from ring buffer.<br>
      Group into <strong>TransferRecords</strong>.<br>
      <code>tx_bytes</code> → <code>COMM_SEND</code><br>
      <code>rx_bytes</code> → <code>COMM_RECV</code>
    </div>
  </div>

  <div style="display:flex; align-items:center; padding:0 6px; color:#3b82f6; font-size:1.6em;">›</div>

  <div style="flex:1; background:var(--card); border:1px solid var(--border); border-top:2px solid #f5a623; border-radius:0 12px 12px 0; padding:24px 18px;">
    <div style="font-family:'Outfit'; font-weight:600; font-size:0.6em; color:#f5a623; text-transform:uppercase; letter-spacing:0.15em; margin-bottom:10px;">Step 3 · Analyze</div>
    <div style="font-family:'Outfit'; font-weight:600; font-size:0.78em; color:#fff; margin-bottom:10px;">Chakra ET JSON</div>
    <div style="font-size:0.65em; color:var(--body); line-height:1.8;">
      One <code>.json</code> per agent/rank.<br>
      Schema: Chakra ET v0.0.4.<br>
      Sequential <code>outputs</code> edges encode happens-before order.
    </div>
  </div>

</div>

<div style="margin-top:18px; background:#050505; border:1px solid #1a1a1a; border-radius:8px; padding:12px 20px; font-size:0.63em; color:#555;">
  <span style="color:var(--accent); font-family:'Outfit'; font-weight:600;">Run: </span>
  <code style="color:#888; font-size:1em;">python3 examples/python/nixl_to_chakra.py --telemetry_dir /tmp/nixl_telemetry/run1 --output_dir /tmp/chakra_traces</code>
</div>

---

### 04b · Events & Schema

# Telemetry Events → Chakra Nodes

## NIXL emits per-transfer events; each group maps to one ET node

<div style="display:flex; gap:24px; margin-top:8px;">

<div style="flex:1.1;">

| Event | Category | Chakra Role |
|---|---|---|
| `agent_xfer_post_time` | PERFORMANCE | `post_us` field |
| `agent_xfer_time` | PERFORMANCE | `duration_micros` |
| `agent_tx_bytes` | TRANSFER | → `COMM_SEND_NODE` |
| `agent_rx_bytes` | TRANSFER | → `COMM_RECV_NODE` |
| `agent_memory_registered` | MEMORY | → `MEM_ALLOC_NODE` ¹ |

<div style="font-size:0.58em; color:#444; margin-top:8px;">¹ future work</div>

<div style="margin-top:16px; background:#050a05; border:1px solid #1a2a1a; border-radius:8px; padding:10px 14px; font-size:0.65em; color:#555; line-height:1.7;">
  <span style="color:var(--accent); font-family:'Outfit'; font-weight:600;">Observed event order:</span><br>
  <code>agent_xfer_post_time</code> → <code>agent_xfer_time</code> → <code>agent_rx_bytes</code>
</div>

</div>

<div style="flex:1;">

<div style="font-size:0.62em; color:#444; font-family:'Outfit'; font-weight:600; text-transform:uppercase; letter-spacing:0.1em; margin-bottom:8px;">Example Node — initiator · rank 0</div>

```json
{
  "schema_version": "0.0.4",
  "pid": 0,
  "agent_name": "initiator",
  "nodes": [{
    "id": 1,
    "name": "nixl_transfer_0",
    "type": "COMM_RECV_NODE",
    "duration_micros": 845,
    "comm_size": 640,
    "comm_src": -1,
    "comm_dst": 0,
    "start_us": 1776112741415941,
    "post_us": 845,
    "outputs": []
  }]
}
```

</div>
</div>

---

### 05 · Future Work

# What Comes Next

## Extending the prototype toward production-grade workload tracing

<div style="display:flex; gap:14px; margin-top:16px;">

  <div style="flex:1; background:var(--card); border:1px solid var(--border); border-radius:12px; padding:20px 18px;">
    <div style="font-family:'Outfit'; font-weight:600; font-size:0.78em; color:var(--accent); margin-bottom:8px;">Cross-Agent Correlation</div>
    <div style="font-size:0.67em; color:var(--body); line-height:1.7;">Match SEND on rank A with RECV on rank B via byte count + timestamp proximity. Enables accurate <code>comm_src</code> / <code>comm_dst</code> edges.</div>
  </div>

  <div style="flex:1; background:var(--card); border:1px solid var(--border); border-radius:12px; padding:20px 18px;">
    <div style="font-family:'Outfit'; font-weight:600; font-size:0.78em; color:#3b82f6; margin-bottom:8px;">Live Handle Telemetry</div>
    <div style="font-size:0.67em; color:var(--body); line-height:1.7;">Use <code>agent.get_xfer_telemetry(handle)</code> for richer per-transfer data — <code>startTime</code>, <code>descCount</code> — directly in the transfer path.</div>
  </div>

  <div style="flex:1; background:var(--card); border:1px solid var(--border); border-radius:12px; padding:20px 18px;">
    <div style="font-family:'Outfit'; font-weight:600; font-size:0.78em; color:#f5a623; margin-bottom:8px;">Memory Tier Nodes</div>
    <div style="font-size:0.67em; color:var(--body); line-height:1.7;"><code>agent_memory_registered</code> → <code>MEM_ALLOC_NODE</code>. Capture when KV-cache buffers are pinned in VRAM, DRAM, or storage.</div>
  </div>

</div>

<div style="display:flex; gap:14px; margin-top:14px;">

  <div style="flex:1; background:var(--card); border:1px solid var(--border); border-radius:12px; padding:20px 18px;">
    <div style="font-family:'Outfit'; font-weight:600; font-size:0.78em; color:#a78bfa; margin-bottom:8px;">Chakra Protobuf Output</div>
    <div style="font-size:0.67em; color:var(--body); line-height:1.7;">Replace JSON with <code>ETWriter</code> protobuf once <code>pip install chakra</code> is available. Directly ingestible by Chakra replay tools.</div>
  </div>

  <div style="flex:1.6; background:#050a05; border:1px solid #1a2a1a; border-radius:12px; padding:20px 18px;">
    <div style="font-family:'Outfit'; font-weight:600; font-size:0.78em; color:#22c55e; margin-bottom:8px;">vLLM / Dynamo Integration</div>
    <div style="font-size:0.67em; color:var(--body); line-height:1.7;">Instrument Dynamo's P/D pipeline to auto-capture traces at inference time. One trace per request batch — per-request KV-cache transfer profiling at scale.</div>
  </div>

</div>

---

<!-- _class: lead -->

### Thank You

# NIXL + Chakra

## Unified observability for KV-cache transfers<br>across the full memory hierarchy

<div style="display:flex; gap:16px; margin-top:40px;">
  <div style="background:#0d0d0d; border:1px solid #1a1a1a; border-radius:10px; padding:12px 22px;">
    <div style="font-family:'Outfit'; font-size:0.58em; color:#444; text-transform:uppercase; letter-spacing:0.12em; margin-bottom:4px;">Converter</div>
    <div style="font-size:0.7em; color:var(--accent); font-family:'Outfit'; font-weight:600;">examples/python/nixl_to_chakra.py</div>
  </div>
  <div style="background:#0d0d0d; border:1px solid #1a1a1a; border-radius:10px; padding:12px 22px;">
    <div style="font-family:'Outfit'; font-size:0.58em; color:#444; text-transform:uppercase; letter-spacing:0.12em; margin-bottom:4px;">Docs</div>
    <div style="font-size:0.7em; color:#3b82f6; font-family:'Outfit'; font-weight:600;">docs/nixl_chakra_trace.md</div>
  </div>
  <div style="background:#0d0d0d; border:1px solid #1a1a1a; border-radius:10px; padding:12px 22px;">
    <div style="font-family:'Outfit'; font-size:0.58em; color:#444; text-transform:uppercase; letter-spacing:0.12em; margin-bottom:4px;">Project</div>
    <div style="font-size:0.7em; color:#f5a623; font-family:'Outfit'; font-weight:600;">mlcommons.org/chakra</div>
  </div>
</div>
