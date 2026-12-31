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

#include "CPU/Cpu.h"

#include <array>

#include "Common/ALU/AluReplyMessage.h"
#include "Common/ALU/AluRequestMessage.h"
#include "Common/HerkusBusTopics.h"
#include "spdlog/spdlog.h"

namespace Arina4SoftwareModel::CPU {

    using ArithmeticAndLogicalUnit::OperationCodes::OperationCodesType;

    Cpu::Cpu() : Cpu(Herkus::HerkusBus::getInstance(), std::make_unique<InstructionDecoder::InstructionDecoder>()) {}

    Cpu::Cpu(Herkus::IHerkusBus& herkus_bus, std::unique_ptr<InstructionDecoder::InstructionDecoder> instruction_decoder)
        : is_initialized_{false},
          stop_cpu_execution_instruction_loop_{false},
          cpu_execute_instruction_thread_{},
          cpu_execute_instruction_mutex_{},
          cpu_execute_instruction_condition_variable_{},
          herkus_bus_{herkus_bus},
          instruction_decoder_{std::move(instruction_decoder)},
          program_counter_{0},
          rom_reply_queue_{},
          register_reply_queue_{},
          next_alu_sequence_number_{0},
          zero_flag_{false},
          carry_flag_{false} {}

    Cpu::~Cpu() = default;

    bool Cpu::Initialize() {
        spdlog::info("[Cpu] Initialize() called...");

        spdlog::info("Subscribe to the Cpu topic on the HerkusBus");

        spdlog::info("[Cpu] Subscribing to ROM reply topic...");
        herkus_bus_.Subscribe(Common::HerkusBusTopics::kRomReplyTopic, [this](const std::string& topic, const nlohmann::json& payload) {
            spdlog::debug("[Cpu] ROM reply on {}: {}", topic, payload.dump());

            Common::Memory::DataByteMessage reply = payload.get<Common::Memory::DataByteMessage>();

            {
                std::lock_guard<std::mutex> lock(cpu_execute_instruction_mutex_);
                rom_reply_queue_.push(reply);
            }

            cpu_execute_instruction_condition_variable_.notify_one();
        });

        spdlog::info("[Cpu] Subscribing to ALU reply topic...");
        herkus_bus_.Subscribe(Common::HerkusBusTopics::kAluReplyTopic, [this](const std::string& topic, const nlohmann::json& message_payload) {
            spdlog::debug("[Cpu] Received message on topic {}: {}", topic, message_payload.dump());
            Common::ALU::AluReplyMessage alu_reply_message = message_payload.get<Common::ALU::AluReplyMessage>();

            {  // protected by mutex
                std::lock_guard<std::mutex> lock(cpu_execute_instruction_mutex_);
                alu_reply_queue_.push(alu_reply_message);
            }  // protected by mutex

            spdlog::debug("[Cpu] Notifying ALU processing loop about new ALU reply message");
            cpu_execute_instruction_condition_variable_.notify_one();
        });

        spdlog::info("[Cpu] Subscribing to Register reply topic...");
        herkus_bus_.Subscribe(Common::HerkusBusTopics::kRegisterReplyTopic, [this](const std::string& topic, const nlohmann::json& payload) {
            spdlog::debug("[Cpu] Register reply on {}: {}", topic, payload.dump());

            auto reply = payload.get<Common::Registers::RegisterMessage>();

            {  // protected by mutex
                std::lock_guard<std::mutex> lock(cpu_execute_instruction_mutex_);
                register_reply_queue_.push(reply);
            }  // protected by mutex

            cpu_execute_instruction_condition_variable_.notify_one();
        });

        is_initialized_ = true;
        spdlog::debug("[Cpu] is_initialized_ set to true");

        spdlog::info("[Cpu] Cpu initialized successfully");
        return true;
    }

    bool Cpu::StartCpu() {
        if (!is_initialized_) {
            spdlog::error("[Cpu] Cannot start: not initialized");
            return false;
        }
        spdlog::info("[Cpu] Starting CPU...");
        stop_cpu_execution_instruction_loop_ = false;
        cpu_execute_instruction_thread_ = std::thread(&Cpu::CpuExecuteInstructionLoop, this);

        return true;
    }

    void Cpu::StopCpu() {
        {  // protected by mutex
            std::lock_guard lock(cpu_execute_instruction_mutex_);
            stop_cpu_execution_instruction_loop_ = true;
        }  // protected by mutex

        cpu_execute_instruction_condition_variable_.notify_all();

        if (cpu_execute_instruction_thread_.joinable()) {
            cpu_execute_instruction_thread_.join();
        }
    }

    void Cpu::CpuExecuteInstructionLoop() {
        spdlog::info("[Cpu] Starting CPU instruction execution loop...");
        while (true) {
            {
                std::lock_guard<std::mutex> lock(cpu_execute_instruction_mutex_);
                if (stop_cpu_execution_instruction_loop_) {
                    return;
                }
            }

            Common::Memory::DataByteMessage reply{};
            Common::Memory::DataByteMessage request{program_counter_, 0, Common::Memory::MemoryOperation::Read, false};
            herkus_bus_.Publish(Common::HerkusBusTopics::kRomRequestTopic, Herkus::json(request));

            {
                std::unique_lock<std::mutex> lock(cpu_execute_instruction_mutex_);
                cpu_execute_instruction_condition_variable_.wait(lock, [this] { return stop_cpu_execution_instruction_loop_ || !rom_reply_queue_.empty(); });

                if (stop_cpu_execution_instruction_loop_) {
                    return;
                }

                reply = rom_reply_queue_.front();
                rom_reply_queue_.pop();
            }

            if (!reply.success) {
                spdlog::error("[Cpu] ROM read failed at {}", reply.offset);
                return;
            }

            const uint8_t instruction_byte = reply.value;

            // After fetching the complete instruction from ROM:
            const std::array<std::uint8_t, 1> instruction_bytes{instruction_byte};
            const Arina4SoftwareModel::InstructionDecoder::DecodeResult decode_result = instruction_decoder_->Decode(instruction_bytes);

            if (const auto* error = std::get_if<InstructionDecoder::DecodeError>(&decode_result)) {
                spdlog::error("[Cpu] Instruction decode failed: {}", static_cast<int>(*error));
                return;
            }

            const Arina4SoftwareModel::InstructionDecoder::DecodedInstruction& decoded_instruction =
                std::get<InstructionDecoder::DecodedInstruction>(decode_result);

            switch (decoded_instruction.opcode) {
                case OperationCodesType::LDI: {
                    const auto* operand = std::get_if<InstructionDecoder::ImmediateOperand>(&decoded_instruction.operand);
                    if (!operand) {
                        spdlog::error("[Cpu] LDI requires an immediate operand");
                        return;
                    }

                    if (!WriteRegister(Regs::RegisterIndex::AC, operand->value)) {
                        return;
                    }

                    zero_flag_ = (operand->value == 0);
                    break;
                }

                case OperationCodesType::MOV_FROM_ACC_TO_REG: {
                    const auto* operand = std::get_if<InstructionDecoder::RegisterOperand>(&decoded_instruction.operand);

                    if (!operand || operand->index > 3) {
                        spdlog::error("[Cpu] MOV requires a valid register operand");
                        return;
                    }

                    const auto accumulator = ReadRegister(Regs::RegisterIndex::AC);
                    if (!accumulator) {
                        return;
                    }

                    const auto destination = static_cast<Regs::RegisterIndex>(static_cast<std::uint8_t>(Regs::RegisterIndex::R0) + operand->index);

                    if (!WriteRegister(destination, *accumulator)) {
                        return;
                    }
                    break;
                }

                case OperationCodesType::ADD: {
                    const auto* operand = std::get_if<InstructionDecoder::RegisterOperand>(&decoded_instruction.operand);

                    if (!operand || operand->index > 3) {
                        spdlog::error("[Cpu] ADD requires a valid register operand");
                        return;
                    }

                    const Regs::RegisterIndex source_register =
                        static_cast<Regs::RegisterIndex>(static_cast<std::uint8_t>(Regs::RegisterIndex::R0) + operand->index);

                    const std::optional<std::uint8_t> accumulator = ReadRegister(Regs::RegisterIndex::AC);
                    if (!accumulator) {
                        return;
                    }

                    const std::optional<std::uint8_t> register_value = ReadRegister(source_register);
                    if (!register_value) {
                        return;
                    }

                    const std::optional<Common::ALU::AluReplyMessage> result = ExecuteAluOperation("ADD", *accumulator, *register_value);
                    if (!result) {
                        return;
                    }

                    if (result->result > 0x0F) {
                        spdlog::error("[Cpu] ALU returned an invalid 4-bit result");
                        return;
                    }

                    if (!WriteRegister(Regs::RegisterIndex::AC, static_cast<std::uint8_t>(result->result))) {
                        return;
                    }

                    zero_flag_ = result->zero_flag;
                    carry_flag_ = result->carry_flag;

                    spdlog::info("[Cpu] ADD result: AC={}, Z={}, C={}", result->result, zero_flag_, carry_flag_);

                    break;
                }

                default:
                    spdlog::error("[Cpu] Instruction execution is not implemented");
                    return;
            }

            program_counter_ += decoded_instruction.length;
        }
    }

    bool Cpu::WriteRegister(Regs::RegisterIndex register_index, std::uint8_t value) {
        Common::Registers::RegisterMessage request{value, register_index, Common::Registers::RegisterOperation::Write, false};

        herkus_bus_.Publish(Common::HerkusBusTopics::kRegisterRequestTopic, Herkus::json(request));

        // protected by mutex
        std::unique_lock<std::mutex> lock(cpu_execute_instruction_mutex_);
        cpu_execute_instruction_condition_variable_.wait(lock, [this] { return stop_cpu_execution_instruction_loop_ || !register_reply_queue_.empty(); });

        if (stop_cpu_execution_instruction_loop_) {
            return false;
        }

        const auto reply = register_reply_queue_.front();
        register_reply_queue_.pop();
        lock.unlock();
        // protected by mutex

        if (!reply.success || reply.register_idx != register_index || reply.operation != Common::Registers::RegisterOperation::Write) {
            spdlog::error("[Cpu] Register write failed or received unexpected reply");
            return false;
        }

        return true;
    }

    std::optional<std::uint8_t> Cpu::ReadRegister(Regs::RegisterIndex register_index) {
        Common::Registers::RegisterMessage request{0, register_index, Common::Registers::RegisterOperation::Read, false};

        herkus_bus_.Publish(Common::HerkusBusTopics::kRegisterRequestTopic, Herkus::json(request));

        // protected by mutex
        std::unique_lock<std::mutex> lock(cpu_execute_instruction_mutex_);
        cpu_execute_instruction_condition_variable_.wait(lock, [this] { return stop_cpu_execution_instruction_loop_ || !register_reply_queue_.empty(); });

        if (stop_cpu_execution_instruction_loop_) {
            return std::nullopt;
        }

        const Common::Registers::RegisterMessage reply = register_reply_queue_.front();
        register_reply_queue_.pop();
        lock.unlock();
        // protected by mutex

        if (!reply.success || reply.register_idx != register_index || reply.operation != Common::Registers::RegisterOperation::Read) {
            spdlog::error("[Cpu] Register read failed or received unexpected reply");
            return std::nullopt;
        }

        return reply.value;
    }

    std::optional<Common::ALU::AluReplyMessage> Cpu::ExecuteAluOperation(const std::string& operation, std::uint8_t accumulator, std::uint8_t operand) {
        Common::ALU::AluRequestMessage request{operation, accumulator, operand, next_alu_sequence_number_++};

        herkus_bus_.Publish(Common::HerkusBusTopics::kAluRequestTopic, Herkus::json(request));

        std::unique_lock<std::mutex> lock(cpu_execute_instruction_mutex_);
        cpu_execute_instruction_condition_variable_.wait(lock, [this] { return stop_cpu_execution_instruction_loop_ || !alu_reply_queue_.empty(); });

        if (stop_cpu_execution_instruction_loop_) {
            return std::nullopt;
        }

        const auto reply = alu_reply_queue_.front();
        alu_reply_queue_.pop();
        lock.unlock();

        if (reply.operation_sequence_number != request.operation_sequence_number || reply.operation_code != request.operation_code || reply.status != "OK") {
            spdlog::error("[Cpu] ALU operation failed or received unexpected reply");
            return std::nullopt;
        }

        return reply;
    }

}  // namespace Arina4SoftwareModel::CPU
