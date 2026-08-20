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

#include "chakra_record_mapper.h"

#include <cstdint>
#include <string_view>

namespace nixl::trace::chakra {
namespace {

ChakraProtoMsg::AttributeProto &
addAttribute(ChakraProtoMsg::Node &node, const char *name) {
    auto *attribute = node.add_attr();
    attribute->set_name(name);
    return *attribute;
}

void
addString(ChakraProtoMsg::Node &node, const char *name, const std::string_view value) {
    addAttribute(node, name).set_string_val(value.data(), value.size());
}

void
addUint64(ChakraProtoMsg::Node &node, const char *name, const std::uint64_t value) {
    addAttribute(node, name).set_uint64_val(value);
}

void
addUint32(ChakraProtoMsg::Node &node, const char *name, const std::uint32_t value) {
    addAttribute(node, name).set_uint32_val(value);
}

void
addInt32(ChakraProtoMsg::Node &node, const char *name, const std::int32_t value) {
    addAttribute(node, name).set_int32_val(value);
}

void
addBool(ChakraProtoMsg::Node &node, const char *name, const bool value) {
    addAttribute(node, name).set_bool_val(value);
}

[[nodiscard]] std::string_view
operationName(const nixl_xfer_op_t operation) noexcept {
    switch (operation) {
    case NIXL_READ:
        return "READ";
    case NIXL_WRITE:
        return "WRITE";
    }
    return "UNKNOWN";
}

[[nodiscard]] std::string_view
memoryTypeName(const nixl_mem_t memory_type) noexcept {
    switch (memory_type) {
    case DRAM_SEG:
        return "DRAM_SEG";
    case VRAM_SEG:
        return "VRAM_SEG";
    case BLK_SEG:
        return "BLK_SEG";
    case OBJ_SEG:
        return "OBJ_SEG";
    case FILE_SEG:
        return "FILE_SEG";
    }
    return "UNKNOWN";
}

[[nodiscard]] std::string_view
statusName(const nixl_status_t status) noexcept {
    switch (status) {
    case NIXL_IN_PROG:
        return "NIXL_IN_PROG";
    case NIXL_SUCCESS:
        return "NIXL_SUCCESS";
    case NIXL_ERR_NOT_POSTED:
        return "NIXL_ERR_NOT_POSTED";
    case NIXL_ERR_INVALID_PARAM:
        return "NIXL_ERR_INVALID_PARAM";
    case NIXL_ERR_BACKEND:
        return "NIXL_ERR_BACKEND";
    case NIXL_ERR_NOT_FOUND:
        return "NIXL_ERR_NOT_FOUND";
    case NIXL_ERR_MISMATCH:
        return "NIXL_ERR_MISMATCH";
    case NIXL_ERR_NOT_ALLOWED:
        return "NIXL_ERR_NOT_ALLOWED";
    case NIXL_ERR_REPOST_ACTIVE:
        return "NIXL_ERR_REPOST_ACTIVE";
    case NIXL_ERR_UNKNOWN:
        return "NIXL_ERR_UNKNOWN";
    case NIXL_ERR_NOT_SUPPORTED:
        return "NIXL_ERR_NOT_SUPPORTED";
    case NIXL_ERR_REMOTE_DISCONNECT:
        return "NIXL_ERR_REMOTE_DISCONNECT";
    case NIXL_ERR_CANCELED:
        return "NIXL_ERR_CANCELED";
    case NIXL_ERR_NO_TELEMETRY:
        return "NIXL_ERR_NO_TELEMETRY";
    }
    return "UNKNOWN";
}

[[nodiscard]] std::string_view
terminalReasonName(const TransferTerminalReason reason) noexcept {
    switch (reason) {
    case TransferTerminalReason::Unknown:
        return "unknown";
    case TransferTerminalReason::Success:
        return "success";
    case TransferTerminalReason::PostError:
        return "post_error";
    case TransferTerminalReason::CompletionError:
        return "completion_error";
    case TransferTerminalReason::RemoteInvalidated:
        return "remote_invalidated";
    case TransferTerminalReason::ReleasedWhileActive:
        return "released_while_active";
    case TransferTerminalReason::Canceled:
        return "canceled";
    }
    return "unknown";
}

} // namespace

ChakraProtoMsg::Node
mapTransferAttempt(const TransferAttemptRecord &record) {
    ChakraProtoMsg::Node node;
    node.set_id(record.attemptId);
    node.set_name(record.operation == NIXL_WRITE ? "nixl.transfer.write" : "nixl.transfer.read");
    node.set_type(ChakraProtoMsg::DATA_OP_NODE);
    node.set_data_op(ChakraProtoMsg::DATA_OP_KV_TRANSFER);
    node.set_start_time_micros(record.startTimeUs);
    node.set_duration_micros(record.observedCompletionDurationUs);

    addUint32(node, "nixl.transfer.record_version", record.version);
    addUint64(node, "nixl.transfer.agent_instance_id", record.agentInstanceId);
    addUint64(node, "nixl.transfer.request_id", record.requestId);
    addUint64(node, "nixl.transfer.attempt_id", record.attemptId);
    addUint32(node, "nixl.transfer.attempt_sequence", record.attemptSequence);
    addString(node, "nixl.transfer.local_agent", record.localAgent);
    addString(node, "nixl.transfer.remote_agent", record.remoteAgent);

    const bool is_write = record.operation == NIXL_WRITE;
    addString(node,
              "nixl.transfer.source_agent",
              is_write ? std::string_view{record.localAgent} : std::string_view{record.remoteAgent});
    addString(node,
              "nixl.transfer.destination_agent",
              is_write ? std::string_view{record.remoteAgent} : std::string_view{record.localAgent});
    addString(node, "nixl.transfer.operation", operationName(record.operation));
    addString(node, "nixl.transfer.backend", record.backend);
    addString(node, "nixl.transfer.local_memory_type", memoryTypeName(record.localMemoryType));
    addString(node, "nixl.transfer.remote_memory_type", memoryTypeName(record.remoteMemoryType));
    addUint64(node, "nixl.transfer.bytes", record.totalBytes);
    addUint64(node, "nixl.transfer.descriptor_count", record.descriptorCount);
    addUint64(node, "nixl.transfer.post_duration_us", record.postDurationUs);
    addString(node, "nixl.transfer.post_status", statusName(record.postStatus));
    addInt32(node, "nixl.transfer.post_status_code", static_cast<std::int32_t>(record.postStatus));
    addString(node, "nixl.transfer.final_status", statusName(record.finalStatus));
    addInt32(node, "nixl.transfer.final_status_code", static_cast<std::int32_t>(record.finalStatus));
    addString(node, "nixl.transfer.terminal_reason", terminalReasonName(record.terminalReason));
    addUint32(node, "nixl.transfer.poll_count", record.pollCount);
    addString(node, "nixl.transfer.completion_timing", "observed_by_polling");
    addBool(node, "nixl.transfer.success", record.finalStatus == NIXL_SUCCESS);

    return node;
}

} // namespace nixl::trace::chakra
