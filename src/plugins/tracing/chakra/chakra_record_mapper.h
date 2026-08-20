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
#ifndef NIXL_SRC_PLUGINS_TRACING_CHAKRA_RECORD_MAPPER_H
#define NIXL_SRC_PLUGINS_TRACING_CHAKRA_RECORD_MAPPER_H

#include "et_def.pb.h"
#include "tracing/transfer_attempt.h"

namespace nixl::trace::chakra {

/** Convert one immutable NIXL terminal attempt into one Chakra data-op node. */
[[nodiscard]] ChakraProtoMsg::Node
mapTransferAttempt(const TransferAttemptRecord &record);

} // namespace nixl::trace::chakra

#endif // NIXL_SRC_PLUGINS_TRACING_CHAKRA_RECORD_MAPPER_H
