# NIXL Transfer Tracing Prototype

## Internship project plan and design document

| | |
|---|---|
| Status | Proposed |
| Duration | 3–4 weeks |
| Project type | Internal prototype |
| Primary implementation language | C++ |
| Primary output | MLCommons Chakra Execution Trace protobuf |

## Executive summary

NIXL currently exposes transfer metrics and per-request timing information, but it does not emit a complete, correlated trace record for each transfer attempt. An exploratory Python converter demonstrated that NIXL telemetry can be shaped into a Chakra-like execution trace. It also exposed the main limitation of the current metric stream: independent events such as transfer duration and byte count have no transfer identity, so an offline reader cannot reliably reconstruct overlapping requests, reposts, peer relationships, or failures.

This project will prototype an internal, exporter-neutral NIXL transfer-tracing interface. NIXL will construct one typed trace record directly from each transfer request lifecycle and deliver completed records to an internal trace sink. A Chakra sink will be the reference implementation and will write schema-valid Chakra protobuf traces.

The project is deliberately narrow. It will not define a stable public ABI, add Python or Rust bindings, replace NIXL metrics, or integrate directly with Dynamo or vLLM. Its purpose is to validate the event semantics, instrumentation points, cost, and usefulness of request-level tracing before a public interface is considered.

## Background

### NIXL

NVIDIA Inference Transfer Library (NIXL) provides a common API for moving inference data, including KV-cache data, between memory and storage tiers. A NIXL agent can select from multiple transfer backends and operate across resources such as GPU memory, host memory, local storage, and object storage.

A typical transfer starts when an application creates a request from local and remote descriptor lists. NIXL selects a compatible backend and retains the operation, peer, descriptors, and backend state in a request handle. Posting may complete immediately or return an in-progress status that the application polls until completion. The same completed handle can later be posted again.

The request handle therefore has the authoritative context needed for tracing: the remote agent, READ or WRITE operation, selected backend, local and remote descriptor types, bytes, descriptor count, status, and timing state.

### Existing NIXL telemetry

NIXL telemetry supports aggregate monitoring through exporters such as Prometheus and exposes per-operation metrics through a shared-memory cyclic buffer.

The checkout used for the initial experiment stores events with a timestamp, category, short name, and unsigned integer value. For a completed transfer it emits separate events for post duration, total duration, byte count, and request count. The public `getXferTelemetry()` API also makes timing, byte count, and descriptor count available from a completed request handle.

These facilities are useful for metrics, but the exported metric events do not form a trace contract. In particular, they do not carry a request or transfer-attempt ID, peer, backend, operation status, or memory-tier information.

### MLCommons Chakra

MLCommons Chakra defines a graph-based Execution Trace (ET) representation for describing performance-relevant AI workload behavior. A trace contains timed nodes, control and data dependencies, typed attributes, and operation-specific information. The protobuf representation is intended to be portable across analysis, replay, simulation, and co-design tools.

Current Chakra node types include compute, communication, memory, storage, and data-operation nodes. Of particular relevance to NIXL, current Chakra `main` defines `DATA_OP_NODE` and the `DATA_OP_KV_TRANSFER` subtype. This provides a natural representation for a NIXL KV-transfer operation while retaining NIXL-specific details as typed Chakra attributes.

Chakra's `outputs` field is tensor/IO metadata, not a graph-edge list. Dependencies are represented through `ctrl_deps` and `data_deps`. The prototype must use the official protobuf schema and writer/reader behavior rather than maintaining a parallel JSON interpretation.

## Existing exploratory prototype

The initial prototype consists of:

- `docs/nixl_chakra_slides.md`
- `docs/nixl_chakra_trace.md`
- `examples/python/nixl_to_chakra.py`
- `examples/python/test_nixl_to_chakra.py`

The experiment showed that a NIXL transfer can become a timed Chakra node using information already collected by NIXL, and that one trace per agent is a practical starting point. It established Chakra as a plausible interchange format for studying NIXL-driven KV movement.

However, the converter groups adjacent metric events heuristically. This works for a controlled serial experiment but not for general NIXL workloads. Concurrent requests can interleave their events, reposts cannot be distinguished, and event loss can produce partial or incorrectly paired records. Peer and backend identity also cannot be recovered reliably from byte counts and timestamp proximity.

The prototype has two additional practical limitations: reading the cyclic buffer advances its reader position, and the emitted JSON does not exactly match the current Chakra protobuf schema.

The exploratory files should be retained as background and test inspiration, but the internship implementation will not extend their heuristic grouping model.

## Upstream changes that affect the project

The local checkout and the upstream projects are evolving. Week 1 must reconcile the implementation with the exact NIXL and Chakra revisions selected for the internship.

### NIXL upstream

The initial work was performed on a local checkout derived from NIXL 0.10 development. More recent upstream NIXL has continued to specialize the existing telemetry stream for metrics:

- The public telemetry event was simplified to an event type and numeric value; its timestamp and category were removed.
- The cyclic-buffer binary version has advanced and readers require an exact version match.
- Metric events are emitted as all-or-none per-transfer batches in the producer staging queue.
- Dropped producer events are counted explicitly.
- Metric selection and low-overhead timing have received additional work.
- The metric exporter contract and naming have changed.

These are positive changes for production metrics, but they make the old timestamp-based offline conversion approach unsuitable as a tracing foundation. The tracing prototype should be a separate signal with a typed record rather than overloading or reversing the metric-oriented upstream changes.

### Chakra upstream

The slide prototype refers to a Chakra 0.0.4-style JSON object. Current Chakra `main` differs in several important ways:

- `DATA_OP_NODE`, `DATA_OP_KV_TRANSFER`, and `STORAGE_NODE` are available.
- Graph dependencies use `ctrl_deps` and `data_deps`.
- `inputs` and `outputs` are `IOInfo` messages.
- Communication size, source, destination, and NIXL metadata are not dedicated `Node` fields and should be expressed as attributes when needed.
- The canonical interchange representation is a protobuf stream containing global metadata and nodes.

The intern will pin or record the Chakra revision used by the prototype and include an automated read-back validation so future schema drift is detected.

## Problem statement

NIXL does not currently produce one trace record that identifies a transfer attempt and preserves its full context. An observer cannot reliably determine the initiating agent and peer, READ or WRITE direction, selected backend and memory tiers, request repost, timing phases, byte and descriptor counts, or final status without reconstructing several independent observations.

That reconstruction becomes ambiguous as soon as requests overlap or telemetry is lost. The project will instead create one correlated record while NIXL still has the authoritative request state. Correlation with a higher-level inference request will be considered in the design, but application context propagation is deferred beyond the core prototype.

## Goals

The project will define a compact internal record for one transfer attempt and populate it directly from the request lifecycle. Stable request identity and unique post/repost identity must make the result correct for overlapping requests, immediate completion, asynchronous completion, and failures.

Completed records will flow through a thread-safe sink with bounded resource usage. The reference sink will emit valid Chakra protobuf rather than reconstructing traces from metric events. The final evaluation will cover correctness, basic overhead, known limitations, and recommendations for future framework integration.

## Non-goals

This is an internal prototype, not a stable public C++ ABI. It will not add Python or Rust bindings or directly integrate with Dynamo, vLLM, or TensorRT-LLM. It will also leave the existing Prometheus and cyclic-buffer metric exporters unchanged.

The project will not require the OpenTelemetry SDK, solve cross-host clock synchronization, or promise full correlation for historical metric files. Broader metadata, connection, allocation, and storage tracing—as well as production hardening of multiple exporters—will remain follow-on work.

## Week-by-week plan

### Week 1: Align the contract and prove the path

- Select and record the NIXL and Chakra revisions used by the project.
- Agree on the transfer record, identity, timing, and terminal-status semantics.
- Validate the intended `DATA_OP_KV_TRANSFER` mapping with official Chakra tooling.
- Build a vertical slice in which one synchronous NIXL transfer produces one valid Chakra node without metric-event reconstruction.

**Milestone:** One real or mocked transfer is captured directly and read back successfully as a schema-valid Chakra trace.

### Week 2: Cover the complete request lifecycle

- Trace immediate completion, asynchronous completion, failures, and reposts.
- Capture peer, operation, backend, memory types, bytes, descriptors, and status from authoritative request state.
- Add a cheap disabled path and bounded, thread-safe record delivery with drop accounting.
- Test overlapping requests, duplicate status checks, error paths, and handle reposts.

**Milestone:** Concurrent and reposted transfers produce distinct, complete, non-duplicated records while existing metrics remain unchanged.

### Week 3: Complete the Chakra sink and demonstration

- Finish the protobuf sink, global metadata, typed attributes, and official read-back tests.
- Run a controlled two-agent example or small nixlbench workload covering representative READ, WRITE, overlap, repost, and error behavior.
- Document how to capture, validate, and inspect a trace.
- Perform a lightweight disabled-versus-enabled overhead check.

**Milestone:** A reproducible NIXL run produces an officially readable trace that explains each transfer's peer, direction, backend, memory tiers, size, timing, and outcome.

### Week 4: Evaluate, harden, and hand off

- Measure disabled, in-memory/no-op, and Chakra-sink configurations.
- Stress bounded buffering, drop reporting, shutdown, and flush behavior.
- Polish the implementation, tests, documentation, and final demonstration.
- Record limitations and recommend the next step toward caller context or framework integration.

**Milestone:** The team receives a tested prototype, reproducible demonstration, overhead results, and a clear follow-on recommendation.

### Three-week fallback

For a three-week internship, Weeks 1–3 are the committed project. Week 3 retains lifecycle correctness, official Chakra validation, documentation, and a lightweight timing comparison. Extended stress testing, deeper performance analysis, and all adapters move to follow-on work.

## Proposed design

### Separation of metrics and traces

Metrics and traces should remain separate signals:

- A metric event is a name/type plus a numeric observation intended for aggregation.
- A transfer trace record is a correlated, structured description of one operation with identity, timestamps, attributes, and final status.

The existing `nixlTelemetryEvent` and exporters should remain focused on metrics. The prototype will introduce an internal trace-record and sink abstraction. It may reuse proven bounded-queue or periodic-flush utilities, but it should not change the meaning of existing metric events.

### Transfer-attempt identity

A request handle can be posted more than once, but only one post may be active at a time. The design therefore needs two levels of identity:

- **Request ID:** assigned when the request handle is created and stable for the handle lifetime.
- **Attempt ID:** assigned on every accepted call to `postXferReq()`, including reposts.

An attempt ID must not be derived from a pointer because addresses can be reused and are not portable in saved traces. For the prototype, a per-agent monotonically increasing 64-bit counter is sufficient. The trace metadata will also contain an agent-instance identity so records from separate process runs are not accidentally combined.

The record should include an attempt sequence number for the request. This makes repost behavior directly inspectable even when request IDs are later obfuscated.

### Proposed internal record

The exact spelling and representation will be finalized during Week 1. A representative model is:

```cpp
struct nixlTransferTraceRecord {
    uint32_t version;

    uint64_t requestId;
    uint64_t attemptId;
    uint32_t attemptSequence;

    std::string localAgent;
    std::string remoteAgent;
    nixl_xfer_op_t operation;
    nixl_backend_t backend;
    nixl_mem_t localMemoryType;
    nixl_mem_t remoteMemoryType;

    uint64_t totalBytes;
    uint64_t descriptorCount;

    uint64_t startTimeMicros;
    uint64_t postDurationMicros;
    uint64_t completionDurationMicros;

    nixl_status_t status;
};
```

Strings in this sketch do not imply that dynamically allocated strings belong on the transfer hot path. The implementation should prefer stable enums, IDs, references, or conversion at export time where practical.

### Direction and peer semantics

NIXL performs one-sided operations from the initiating agent:

- For a WRITE, the local agent is the source and the remote agent is the destination.
- For a READ, the remote agent is the source and the local agent is the destination.

Therefore, source and destination should be derived from the operation and known peer. The project should not wait for or attempt to match a second event from the remote agent. A remote process may not execute a corresponding NIXL API call at all.

### Timestamp semantics

Durations and ordering must use a monotonic clock. Wall-clock time can jump and should not be used to measure transfer latency.

The proposed representation is:

- Store the monotonic start point on the active request attempt.
- Record post duration when `postXferReq()` returns.
- Record completion duration when success or failure is observed.
- Convert the start point to microseconds relative to the trace session's monotonic origin.
- Optionally store one wall-clock anchor in global trace metadata for approximate alignment with other tools.

NIXL discovers asynchronous completion when the application polls. Consequently, the end timestamp represents **completion observed by NIXL**, not necessarily the exact instant when hardware completed the transfer. The trace and documentation must name this limitation explicitly. Backend-provided completion timestamps are outside the core project scope.

### Trace lifecycle state

The request handle will retain the small amount of state needed for the currently active trace attempt:

- request ID
- next attempt sequence
- active attempt ID
- monotonic start point
- post duration or post timestamp
- flag indicating whether a terminal record has already been emitted

Required lifecycle behavior:

1. Allocate a new attempt ID when a valid post begins.
2. Capture the start before backend posting.
3. Capture post duration after the backend returns.
4. If posting completes synchronously, emit one terminal record immediately.
5. If posting returns in progress, keep the attempt active.
6. On a later status check, emit one terminal success or failure record.
7. Do not emit the same terminal record on repeated status checks.
8. A repost receives a new attempt ID and increments the attempt sequence.
9. Clearly define whether validation failures occurring before the backend post create trace records. The recommended rule is to trace attempts once a non-null request has been accepted for posting, including terminal pre-backend errors, because these failures are operationally useful.

### Internal sink interface

The sink interface should be intentionally small. A possible shape is:

```cpp
class nixlTraceSink {
public:
    virtual ~nixlTraceSink() = default;

    virtual bool
    submit(nixlTransferTraceRecord &&record) = 0;

    virtual void
    flush() = 0;
};
```

The design may instead place a bounded queue in the core and invoke a sink from a background thread. Whichever boundary is chosen, it must provide:

- a cheap disabled check before constructing a record
- thread-safe submission
- no blocking I/O on the transfer hot path
- bounded memory usage
- an explicit count of dropped records
- deterministic flush during a normal agent shutdown
- clear ownership of strings and other variable-sized data

The prototype may use internal configuration such as:

```text
NIXL_TRACE_ENABLE=true
NIXL_TRACE_EXPORTER=CHAKRA
NIXL_TRACE_DIR=/tmp/nixl_traces
NIXL_TRACE_BUFFER_SIZE=4096
```

Names are provisional and need not become public configuration.

### Instrumentation points

The primary changes are expected around the request handle and these agent paths:

- request creation: assign the stable request ID and retain descriptor/memory metadata
- `postXferReq()`: begin an attempt and record post outcome
- synchronous completion: finalize immediately
- `getXferStatus()`: finalize asynchronous success or failure exactly once
- release/cancel: optionally finalize an active attempt as canceled if NIXL can identify that state reliably

The current `updateRequestStats()` implementation is a useful starting point, but tracing should construct one typed record instead of publishing several independent metric observations.

### Chakra mapping

The primary mapping will be evaluated and finalized in Week 1. The recommended default is:

| NIXL concept | Chakra representation |
|---|---|
| Transfer attempt | One `Node` |
| Node type | `DATA_OP_NODE` |
| Data operation | `DATA_OP_KV_TRANSFER` |
| Start | `start_time_micros` relative to trace origin |
| Duration | `duration_micros` using observed-completion duration |
| Request/attempt identity | Typed attributes |
| Local/remote agent | Typed string attributes |
| READ/WRITE | Typed string or integer attribute |
| Source/destination | Derived typed attributes |
| Backend | Typed attribute |
| Local/remote memory type | Typed attributes |
| Bytes/descriptors | Typed unsigned-integer attributes |
| Post duration | Typed unsigned-integer attribute |
| Final status | Typed integer and/or string attribute |

Proposed attribute names include:

```text
nixl.request_id
nixl.attempt_id
nixl.attempt_sequence
nixl.local_agent
nixl.remote_agent
nixl.operation
nixl.source_agent
nixl.destination_agent
nixl.backend
nixl.local_memory_type
nixl.remote_memory_type
nixl.bytes
nixl.descriptor_count
nixl.post_duration_us
nixl.status
nixl.completion_semantics = "observed"
```

The exporter must not create sequential dependencies merely because records appear next to one another in a file. Temporal order does not imply a control dependency, and overlapping transfers must remain independent. `ctrl_deps` or `data_deps` should be populated only when NIXL has a real dependency to express. Dependency synthesis for a higher-level inference request is future framework-integration work.

A secondary COMM_SEND/COMM_RECV mapping may be documented or prototyped if a specific downstream replay tool requires it. It is not required for the core milestone, and the project must not fabricate a remote-side operation.

### Optional caller trace context

The record layout should leave room for a future parent trace ID, span ID, or opaque correlation token supplied by an inference framework. Propagation through the public NIXL API is not part of this internship. If time permits, the prototype may include an internal-only field or test hook demonstrating how a caller context would be retained from request creation to export.

This follows the general OpenTelemetry model of spans, attributes, status, and context propagation without requiring the OpenTelemetry C++ SDK in NIXL core.

### Privacy and trace portability

Agent names, storage keys, notification payloads, and raw virtual addresses may contain deployment-specific or sensitive information. The initial record must not export:

- descriptor addresses
- object keys or file paths
- notification message contents
- serialized remote metadata

Agent names are useful for the internal prototype but should be treated as potentially sensitive. The design document should recommend hashing, remapping, or configurable omission before traces are shared outside the originating environment.

## Testing strategy

### Unit tests

Tests should cover at least:

- synchronous successful transfer
- asynchronous successful transfer
- backend post failure
- asynchronous completion failure
- repeated `getXferStatus()` after completion emits no duplicate
- repost of the same request creates a distinct attempt
- two overlapping request handles retain independent fields and timing
- READ and WRITE produce the correct derived source/destination
- zero-byte or multi-descriptor requests, if valid in NIXL
- disabled tracing does not allocate or enqueue trace records
- full queue drops a whole trace record and increments the drop count
- agent shutdown flushes accepted records

### Chakra serialization tests

- Write global metadata and at least one transfer node using the official protobuf schema.
- Read the produced file through the official Chakra reader.
- Verify node type, data-operation subtype, timestamps, duration, and attributes.
- Verify overlapping nodes are not connected by invented dependencies.
- Reject or clearly diagnose incompatible Chakra schema versions.

### End-to-end test

Use a controlled two-agent example or a small nixlbench configuration:

1. Enable the internal trace sink.
2. Perform multiple READ and WRITE transfers, including overlapping requests if supported by the example.
3. Repost at least one request handle.
4. Shut down cleanly to flush the trace.
5. Validate and summarize the trace.

The final summary should be able to report, for each attempt, the peer, operation, backend, memory tiers, bytes, post time, total observed duration, and status.

### Performance evaluation

The project is a prototype, but tracing cannot ignore hot-path cost. Compare at least:

1. tracing disabled
2. tracing enabled with a no-op or in-memory sink
3. tracing enabled with the Chakra sink

Measure transfer API latency and throughput over enough iterations to reduce noise. Report the workload, backend, request size, concurrency, machine configuration, and confidence/variation. The internship should produce data rather than promise a fixed overhead target before measurement.

## Deliverables

The implementation deliverables are the internal transfer record and lifecycle state, bounded sink/queue, and Chakra protobuf sink. These will be accompanied by unit tests and official Chakra serialization/read-back tests.

The demonstration deliverables are a reproducible two-agent or nixlbench run, an example trace, and instructions for capturing and inspecting it. The handoff will include basic performance and drop-behavior results, an updated design document, and a short presentation of findings, limitations, and recommended next steps.

## Acceptance criteria

The core project is complete when:

- Every traced post/repost attempt has a unique identity.
- Immediate, asynchronous, and failed attempts generate at most one terminal record.
- Concurrent requests cannot mix their metadata or timing.
- READ/WRITE source and destination are derived correctly without remote-event matching.
- Records contain the agreed peer, operation, backend, memory, byte, descriptor, timing, and status fields.
- Generated output is parsed successfully by official Chakra tooling.
- The trace uses schema-correct fields and typed attributes.
- No false sequential dependencies are added.
- Queue overflow is observable through a dropped-record count.
- Existing metrics continue to behave independently.
- Disabled and enabled overhead measurements are documented.
- Capture and validation can be reproduced by another team member from the checked-in instructions.

## Risks and mitigations

| Risk | Impact | Mitigation |
|---|---|---|
| NIXL upstream changes during the internship | Rework or conflicts | Select and record a baseline in Week 1; keep the trace layer narrow and separate from metrics. |
| Chakra schema/tooling changes | Invalid or brittle output | Pin a revision and run official read-back validation in CI or the test workflow. |
| Completion is detected late by polling | Inflated duration | Name it observed completion, test the behavior, and avoid claiming hardware completion precision. |
| Hot-path allocation or locking is excessive | Prototype is not credible | Use a disabled fast path, compact state, bounded queues, and measure the result. |
| Scope expands into public API or framework integration | Core work remains unfinished | Keep all interfaces internal and treat adapters/context propagation as follow-on work. |
| Trace queue overflows | Incomplete analysis | Drop whole records, count drops, and export the count in trace metadata. |
| Agent names or descriptors expose sensitive information | Traces cannot be shared safely | Exclude addresses/payloads and document anonymization requirements. |

## Stretch goals

Only begin these after all acceptance criteria are met:

- **OpenTelemetry adapter:** Convert a NIXL transfer record into a span with attributes and status. OpenTelemetry context propagation remains application-owned.
- **NVTX adapter:** Emit process ranges for local profiling. NVTX supports arbitrarily overlapping ranges and cross-thread range completion through correlation IDs, making it suitable for NIXL's asynchronous operations.
- **Caller correlation hook:** Demonstrate an opaque parent/request context carried from request creation to the record.
- **COMM node compatibility mode:** Generate communication-node output for a named downstream simulator and document the one-sided mapping.
- **Memory or storage events:** Add registration or storage-operation tracing after transfer tracing is complete and semantically validated.

## Expected final demonstration

The final demonstration should run a small NIXL workload and answer a concrete set of questions from the generated Chakra trace:

- Which transfer attempts occurred?
- Which attempts were reposts of the same request?
- Which agents were the source and destination?
- Was each operation a READ or WRITE?
- Which backend and memory tiers were selected?
- How many bytes and descriptors were transferred?
- How much time was spent before backend post and before observed completion?
- Which attempts failed?
- Were any trace records dropped?

This demonstration is the product outcome of the internship. The internal API and exporter are the mechanisms used to produce it.

## References

- [NIXL repository](https://github.com/ai-dynamo/nixl)
- [Current NIXL telemetry documentation](https://github.com/ai-dynamo/nixl/blob/main/docs/telemetry.md)
- [NIXL releases](https://github.com/ai-dynamo/nixl/releases)
- [MLCommons Chakra repository](https://github.com/mlcommons/chakra)
- [Chakra protobuf ET schema](https://github.com/mlcommons/chakra/blob/main/schema/protobuf/et_def.proto)
- [MLCommons Chakra overview](https://mlcommons.org/working-groups/research/chakra/)
- [OpenTelemetry trace concepts](https://opentelemetry.io/docs/concepts/signals/traces/)
- [OpenTelemetry tracing API specification](https://opentelemetry.io/docs/specs/otel/trace/api/)
- [NVTX markers and ranges](https://nvidia.github.io/NVTX/doxygen/)
