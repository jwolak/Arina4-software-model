/*-
 * BSD 3-Clause License
 *
 * Copyrights 2026, Janusz Wolak
 * All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 * 3. Neither the name of the University nor the names of its contributors
 *    may be used to endorse or promote products derived from this software
 *    without specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY THE REGENTS AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE REGENTS OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 *
 */

#pragma once

#include <cstdint>
#include <limits>
#include <stdexcept>

#include "MemoryOperation.h"
#include "nlohmann/json.hpp"

namespace Arina4SoftwareModel::Common::Memory {
    struct DataByteMessage {
        std::uint16_t offset{};
        std::uint8_t value{};
        MemoryOperation operation{MemoryOperation::Read};
        bool success{false};
    };

    inline void to_json(nlohmann::json& to_json_obj, const DataByteMessage& data_byte_message) {
        to_json_obj = nlohmann::json{{"offset", data_byte_message.offset},
                                     {"value", data_byte_message.value},
                                     {"operation", data_byte_message.operation},
                                     {"success", data_byte_message.success}};
    }

    inline void from_json(const nlohmann::json& from_json_obj, DataByteMessage& data_byte_message) {
        const auto& offset = from_json_obj.at("offset");
        if (!offset.is_number_integer() || offset < 0 || offset > std::numeric_limits<std::uint16_t>::max()) {
            throw std::out_of_range("Memory offset is not a valid 16-bit unsigned integer");
        }
        const auto& value = from_json_obj.at("value");
        if (!value.is_number_integer() || value < 0 || value > std::numeric_limits<std::uint8_t>::max()) {
            throw std::out_of_range("Memory value is not a valid byte");
        }
        const auto& operation = from_json_obj.at("operation");
        if (!operation.is_number_integer() || operation < std::numeric_limits<int>::min() || operation > std::numeric_limits<int>::max()) {
            throw std::out_of_range("Memory operation is not a valid integer");
        }
        offset.get_to(data_byte_message.offset);
        value.get_to(data_byte_message.value);
        operation.get_to(data_byte_message.operation);
        from_json_obj.at("success").get_to(data_byte_message.success);
    }

}  // namespace Arina4SoftwareModel::Common::Memory