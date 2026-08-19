/*
 * SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
 * SPDX-License-Identifier: Apache-2.0
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 * http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */
#ifndef NIXL_SRC_CORE_TRACING_TRANSFER_ATTEMPT_H
#define NIXL_SRC_CORE_TRACING_TRANSFER_ATTEMPT_H

#include <chrono>
#include <cstdint>
#include <string>

#include "nixl_types.h"

namespace nixl::trace {

/**
 * @brief Why NIXL stopped tracking an accepted transfer attempt.
 *
 * finalStatus preserves the last NIXL status, while this enum distinguishes
 * terminal paths that cannot be represented precisely by nixl_status_t. In
 * particular, releasing an active request does not prove backend cancellation.
 */
enum class TransferTerminalReason : std::uint8_t {
    Unknown = 0,
    Success,
    PostError,
    CompletionError,
    RemoteInvalidated,
    ReleasedWhileActive,
    Canceled,
};

/**
 * @brief Mutable tracing state for the currently active post of a request.
 *
 * A nixlXferReqH owns one instance. It is initialized for each accepted
 * postXferReq() and reset before a valid repost. Stable request context such as
 * the request id, peer, operation, descriptors, and backend remains on the
 * request handle and is not duplicated here.
 */
struct TransferAttemptState {
    /** Unique id for this accepted post/repost. */
    std::uint64_t attemptId{0};

    /** Zero-based attempt number within the reusable request. */
    std::uint32_t attemptSequence{0};

    /** Monotonic time captured immediately before backend postXfer(). */
    std::chrono::steady_clock::time_point startTime{};

    /** Microseconds from startTime until backend postXfer() returns. */
    std::uint64_t postDurationUs{0};

    /** Number of actual backend checkXfer() calls made for this attempt. */
    std::uint32_t pollCount{0};

    /** Immediate status returned by backend postXfer(). */
    nixl_status_t postStatus{NIXL_ERR_NOT_POSTED};

    /** True after an accepted post and before terminal finalization. */
    bool active{false};

    /** Guards against emitting the terminal record more than once. */
    bool terminalRecordEmitted{false};
};

/**
 * @brief Immutable description of one completed, failed, or abandoned attempt.
 *
 * NIXL core builds this record from the request's stable context and its final
 * TransferAttemptState. The composite tracer delivers it to tracing backends;
 * the Chakra backend will map one record to one Chakra node.
 */
struct TransferAttemptRecord {
    /** Version of this NIXL-internal record contract, not the Chakra schema. */
    std::uint32_t version{1};

    /** Identity of the nixlAgent instance that produced the record. */
    std::uint64_t agentInstanceId{0};

    /** Stable identity of the reusable nixlXferReqH. */
    std::uint64_t requestId{0};

    /** Unique identity of this accepted post/repost. */
    std::uint64_t attemptId{0};

    /** Zero-based attempt number within requestId. */
    std::uint32_t attemptSequence{0};

    /** Agent that owns and posts the request. */
    std::string localAgent;

    /** Peer whose registered resources are addressed by the request. */
    std::string remoteAgent;

    /** READ or WRITE from the initiating agent's perspective. */
    nixl_xfer_op_t operation{NIXL_READ};

    /** Memory type of the local/initiating descriptors. */
    nixl_mem_t localMemoryType{DRAM_SEG};

    /** Memory type of the remote/target descriptors. */
    nixl_mem_t remoteMemoryType{DRAM_SEG};

    /** Selected data-transfer backend, such as UCX; not a tracing backend. */
    nixl_backend_t backend;

    /** Sum of bytes represented by the request's transfer descriptors. */
    std::uint64_t totalBytes{0};

    /** Number of backend-facing descriptors after NIXL preparation/merging. */
    std::uint64_t descriptorCount{0};

    /** Attempt start in microseconds relative to the agent trace origin. */
    std::uint64_t startTimeUs{0};

    /** Microseconds from attempt start until backend postXfer() returns. */
    std::uint64_t postDurationUs{0};

    /** Microseconds from attempt start until NIXL observes a terminal path. */
    std::uint64_t observedCompletionDurationUs{0};

    /** Immediate status returned by backend postXfer(). */
    nixl_status_t postStatus{NIXL_ERR_NOT_POSTED};

    /** Last NIXL status observed when this record was finalized. */
    nixl_status_t finalStatus{NIXL_ERR_NOT_POSTED};

    /** Reason this record was finalized, including trace-only terminal paths. */
    TransferTerminalReason terminalReason{TransferTerminalReason::Unknown};

    /** Final number of actual backend completion checks for this attempt. */
    std::uint32_t pollCount{0};
};

} // namespace nixl::trace

#endif // NIXL_SRC_CORE_TRACING_TRANSFER_ATTEMPT_H
