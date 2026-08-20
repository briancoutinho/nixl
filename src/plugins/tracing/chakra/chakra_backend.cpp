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

#include "chakra_backend.h"

#include <cctype>
#include <system_error>
#include <unistd.h>

#include "chakra_protobuf_stream.h"
#include "chakra_record_mapper.h"
#include "common/configuration.h"
#include "common/nixl_log.h"
#include "et_def.pb.h"
#include "tracing/trace_plugin.h"

namespace nixl::trace::chakra {
namespace {

[[nodiscard]] std::string
sanitizeAgentName(const std::string_view agent_name) {
    std::string result;
    result.reserve(agent_name.size());
    for (const unsigned char character : agent_name) {
        result.push_back(std::isalnum(character) || character == '-' || character == '_'
                             ? static_cast<char>(character)
                             : '_');
    }
    return result.empty() ? "agent" : result;
}

[[nodiscard]] std::filesystem::path
makeOutputPath(const std::string_view agent_name) {
    const auto configured_directory =
        nixl::config::getValueOptional<std::filesystem::path>(traceDirectoryVariable);
    if (!configured_directory || configured_directory->empty()) {
        throw std::runtime_error(std::string(traceDirectoryVariable) +
                                 " must name a non-empty output directory");
    }

    std::error_code error;
    std::filesystem::create_directories(*configured_directory, error);
    if (error) {
        throw std::runtime_error("failed to create Chakra trace directory '" +
                                 configured_directory->string() + "': " + error.message());
    }

    return *configured_directory /
           (sanitizeAgentName(agent_name) + "." + std::to_string(::getpid()) + ".et");
}

void
addMetadataString(ChakraProtoMsg::GlobalMetadata &metadata,
                  const char *name,
                  const std::string_view value) {
    auto *attribute = metadata.add_attr();
    attribute->set_name(name);
    attribute->set_string_val(value.data(), value.size());
}

void
addMetadataUint64(ChakraProtoMsg::GlobalMetadata &metadata,
                  const char *name,
                  const std::uint64_t value) {
    auto *attribute = metadata.add_attr();
    attribute->set_name(name);
    attribute->set_uint64_val(value);
}

} // namespace

ChakraTraceBackend::ChakraTraceBackend(const std::string_view agent_name)
    : agentName_(agent_name),
      outputPath_(makeOutputPath(agentName_)),
      output_(outputPath_, std::ios::binary | std::ios::trunc) {
    if (!output_.is_open()) {
        throw std::runtime_error("failed to open Chakra trace file '" + outputPath_.string() +
                                 "'");
    }

    ChakraProtoMsg::GlobalMetadata metadata;
    metadata.set_version("1.0.0");
    addMetadataString(metadata, "nixl.trace.format", "chakra_execution_trace");
    addMetadataString(metadata, "nixl.trace.agent", agentName_);
    addMetadataUint64(metadata, "nixl.trace.process_id", static_cast<std::uint64_t>(::getpid()));
    addMetadataString(metadata, "nixl.trace.completion_timing", "observed_by_polling");

    if (!writeDelimitedMessage(output_, metadata)) {
        throw std::runtime_error("failed to write Chakra GlobalMetadata to '" +
                                 outputPath_.string() + "'");
    }
    output_.flush();
    if (!output_) {
        throw std::runtime_error("failed to flush Chakra GlobalMetadata to '" +
                                 outputPath_.string() + "'");
    }

    NIXL_INFO << "Chakra transfer tracing enabled: " << outputPath_.string();
}

ChakraTraceBackend::~ChakraTraceBackend() {
    try {
        std::lock_guard<std::mutex> lock(outputMutex_);
        if (output_.is_open()) {
            output_.flush();
            if (!output_) {
                noteWriteFailure("final flush failed");
            }
            output_.close();
        }
    }
    catch (const std::exception &exception) {
        noteWriteFailure(exception.what());
    }
    catch (...) {
        noteWriteFailure("unknown exception during close");
    }

    const std::uint64_t failures = writeFailures();
    if (failures != 0) {
        try {
            NIXL_WARN << "Chakra trace '" << outputPath_.string() << "' closed after " << failures
                      << " write failure(s); successfully wrote " << recordsWritten()
                      << " transfer record(s)";
        }
        catch (...) {
        }
    }
}

void
ChakraTraceBackend::recordTransferAttempt(const TransferAttemptRecord &record) noexcept {
    try {
        ChakraProtoMsg::Node node = mapTransferAttempt(record);
        std::lock_guard<std::mutex> lock(outputMutex_);
        if (!writeDelimitedMessage(output_, node)) {
            noteWriteFailure("protobuf serialization or stream write failed");
            return;
        }

        // This is intentionally synchronous for the POC: do not return to the
        // completion path until this record has reached the ostream. This is
        // not an fsync and therefore does not promise durable storage.
        output_.flush();
        if (!output_) {
            noteWriteFailure("record flush failed");
            return;
        }
        recordsWritten_.fetch_add(1, std::memory_order_relaxed);
    }
    catch (const std::exception &exception) {
        noteWriteFailure(exception.what());
    }
    catch (...) {
        noteWriteFailure("unknown exception while recording a transfer attempt");
    }
}

void
ChakraTraceBackend::noteWriteFailure(const char *detail) noexcept {
    writeFailures_.fetch_add(1, std::memory_order_relaxed);
    if (!failureReported_.exchange(true, std::memory_order_relaxed)) {
        try {
            NIXL_ERROR << "Chakra trace write failed for '" << outputPath_.string()
                       << "'; subsequent transfer tracing will continue: " << detail;
        }
        catch (...) {
        }
    }
}

std::unique_ptr<TraceBackend>
createChakraBackend(const nixlTraceBackendInitParams &init_params) noexcept {
    try {
        return std::make_unique<ChakraTraceBackend>(init_params.agentName);
    }
    catch (const std::exception &exception) {
        try {
            NIXL_ERROR << "Failed to create Chakra trace backend: " << exception.what();
        }
        catch (...) {
        }
        return nullptr;
    }
    catch (...) {
        try {
            NIXL_ERROR << "Failed to create Chakra trace backend: unknown exception";
        }
        catch (...) {
        }
        return nullptr;
    }
}

} // namespace nixl::trace::chakra
