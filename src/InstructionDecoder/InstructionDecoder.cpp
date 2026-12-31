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

#include "InstructionDecoder/InstructionDecoder.h"

#include <span>

#include "OperationCodes/OperationCodesType.h"

namespace Arina4SoftwareModel::InstructionDecoder {
    [[nodiscard]] DecodeResult InstructionDecoder::Decode(std::span<const std::uint8_t> bytes) const {
        if (bytes.empty()) {
            return DecodeError::EmptyInput;
        }

        const std::uint8_t byte = bytes[0];
        const std::uint8_t opcode = byte >> 4;
        const std::uint8_t operand = byte & 0x0F;

        switch (opcode) {
            case 0x1:  // LDI A, imm4
                return DecodedInstruction{ArithmeticAndLogicalUnit::OperationCodes::OperationCodesType::LDI, ImmediateOperand{operand}, 1};

            case 0x2:  // ADD A, Rn
            case 0x5:  // MOV Rn, A
                if ((operand & 0x0C) != 0) {
                    return DecodeError::ReservedBitsSet;
                }

                return DecodedInstruction{opcode == 0x2 ? ArithmeticAndLogicalUnit::OperationCodes::OperationCodesType::ADD
                                                        : ArithmeticAndLogicalUnit::OperationCodes::OperationCodesType::MOV_FROM_ACC_TO_REG,
                                          RegisterOperand{static_cast<std::uint8_t>(operand & 0x03)}, 1};

            default:
                return DecodeError::UnsupportedOpcode;
        }
    }
}  // namespace Arina4SoftwareModel::InstructionDecoder