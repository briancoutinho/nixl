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

#include "chakra_protobuf_stream.h"

#include <cstdint>
#include <istream>
#include <limits>
#include <ostream>
#include <string>

namespace nixl::trace::chakra {

bool
writeDelimitedMessage(std::ostream &output, const google::protobuf::MessageLite &message)
{
    std::string serialized;
    if (!message.SerializeToString(&serialized) ||
        serialized.size() > std::numeric_limits<std::uint32_t>::max()) {
        return false;
    }

    std::uint32_t size = static_cast<std::uint32_t>(serialized.size());
    while (size >= 0x80U) {
        output.put(static_cast<char>((size & 0x7fU) | 0x80U));
        size >>= 7U;
    }
    output.put(static_cast<char>(size));
    output.write(serialized.data(), static_cast<std::streamsize>(serialized.size()));
    return output.good();
}

DelimitedReadStatus
readDelimitedMessage(std::istream &input,
                     google::protobuf::MessageLite &message,
                     std::string &error)
{
    error.clear();
    std::uint32_t size = 0;

    for (unsigned int index = 0; index < 5; ++index) {
        const int next = input.get();
        if (next == std::char_traits<char>::eof()) {
            if (index == 0 && input.eof()) {
                return DelimitedReadStatus::EndOfFile;
            }
            error = "truncated varint32 message length";
            return DelimitedReadStatus::Error;
        }

        const auto byte = static_cast<std::uint8_t>(next);
        if (index == 4 && (byte & 0xf0U) != 0) {
            error = "message length exceeds varint32";
            return DelimitedReadStatus::Error;
        }

        size |= static_cast<std::uint32_t>(byte & 0x7fU) << (index * 7U);
        if ((byte & 0x80U) == 0) {
            std::string serialized(size, '\0');
            if (size != 0) {
                input.read(serialized.data(), static_cast<std::streamsize>(size));
                if (input.gcount() != static_cast<std::streamsize>(size)) {
                    error = "truncated protobuf message";
                    return DelimitedReadStatus::Error;
                }
            }
            if (!message.ParseFromString(serialized)) {
                error = "invalid protobuf message";
                return DelimitedReadStatus::Error;
            }
            return DelimitedReadStatus::Message;
        }
    }

    error = "unterminated varint32 message length";
    return DelimitedReadStatus::Error;
}

} // namespace nixl::trace::chakra
