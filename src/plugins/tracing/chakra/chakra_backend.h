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
#ifndef NIXL_SRC_PLUGINS_TRACING_CHAKRA_BACKEND_H
#define NIXL_SRC_PLUGINS_TRACING_CHAKRA_BACKEND_H

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>

#include "tracing/trace.h"

struct nixlTraceBackendInitParams;

namespace nixl::trace::chakra {

inline constexpr char traceDirectoryVariable[] = "NIXL_CHAKRA_TRACE_DIR";

/**
 * Synchronous proof-of-concept Chakra sink.
 *
 * Each terminal record is mapped, serialized, flushed, and returned from
 * recordTransferAttempt() on the caller's thread. A mutex preserves protobuf
 * stream framing when different transfer-completion threads write at once.
 */
class ChakraTraceBackend final : public TraceBackend {
public:
    explicit ChakraTraceBackend(std::string_view agent_name);
    ~ChakraTraceBackend() override;

    [[nodiscard]] std::unique_ptr<SpanBackend>
    beginSpan(std::string_view, Kind) override {
        return nullptr;
    }

    void
    mark(std::string_view, Kind) override {}

    void
    recordTransferAttempt(const TransferAttemptRecord &record) noexcept override;

    void
    pushCorrelationId(std::uint64_t) override {}

    void
    popCorrelationId() override {}

    [[nodiscard]] std::string_view
    name() const noexcept override {
        return "chakra";
    }

    [[nodiscard]] const std::filesystem::path &
    outputPath() const noexcept {
        return outputPath_;
    }

    [[nodiscard]] std::uint64_t
    recordsWritten() const noexcept {
        return recordsWritten_.load(std::memory_order_relaxed);
    }

    [[nodiscard]] std::uint64_t
    writeFailures() const noexcept {
        return writeFailures_.load(std::memory_order_relaxed);
    }

private:
    void
    noteWriteFailure(const char *detail) noexcept;

    const std::string agentName_;
    const std::filesystem::path outputPath_;
    std::ofstream output_;
    std::mutex outputMutex_;
    std::atomic<std::uint64_t> recordsWritten_{0};
    std::atomic<std::uint64_t> writeFailures_{0};
    std::atomic<bool> failureReported_{false};
};

[[nodiscard]] std::unique_ptr<TraceBackend>
createChakraBackend(const nixlTraceBackendInitParams &init_params) noexcept;

} // namespace nixl::trace::chakra

#endif // NIXL_SRC_PLUGINS_TRACING_CHAKRA_BACKEND_H
