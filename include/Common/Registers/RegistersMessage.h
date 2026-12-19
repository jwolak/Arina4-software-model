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

#include "Registers/RegisterIndex.h"
#include "RegisterOperation.h"
#include "nlohmann/json.hpp"

namespace Arina4SoftwareModel::Common::Registers {
    struct RegisterMessage {
        uint8_t value{};
        Regs::RegisterIndex register_idx{Regs::RegisterIndex::AC};
        RegisterOperation operation{RegisterOperation::Read};
        bool success{false};
    };

    inline void to_json(nlohmann::json& to_json_obj, const RegisterMessage& register_message) {
        to_json_obj = nlohmann::json{{"register_idx", register_message.register_idx},
                                     {"value", register_message.value},
                                     {"operation", register_message.operation},
                                     {"success", register_message.success}};
    }

    inline void from_json(const nlohmann::json& from_json_obj, RegisterMessage& register_message) {
        from_json_obj.at("register_idx").get_to(register_message.register_idx);
        from_json_obj.at("value").get_to(register_message.value);
        from_json_obj.at("operation").get_to(register_message.operation);
        if (from_json_obj.contains("success")) {
            from_json_obj.at("success").get_to(register_message.success);
        }
    }

}  // namespace Arina4SoftwareModel::Common::Registers