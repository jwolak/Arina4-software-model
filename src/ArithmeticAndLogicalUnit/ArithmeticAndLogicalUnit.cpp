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

#include "ArithmeticAndLogicalUnit/ArithmeticAndLogicalUnit.h"

#include "ArithmeticAndLogicalUnit/ALUExecutor/ALUExecutor.h"
#include "Common/ALU/AluReplyMessage.h"
#include "Common/ALU/AluRequestMessage.h"
#include "Common/HerkusBusTopics.h"
#include "spdlog/spdlog.h"

namespace Arina4SoftwareModel::ArithmeticAndLogicalUnit {
    ArithmeticAndLogicalUnit::ArithmeticAndLogicalUnit()
        : ArithmeticAndLogicalUnit(Herkus::HerkusBus::getInstance(), std::make_unique<ALUExecutor::ALUExecutor>()) {}

    ArithmeticAndLogicalUnit::ArithmeticAndLogicalUnit(Herkus::IHerkusBus& herkus_bus, std::unique_ptr<ALUExecutor::IALUExecutor> alu_executor)
        : is_initialized_(false), herkus_bus_(herkus_bus), alu_executor_(std::move(alu_executor)) {}

    bool ArithmeticAndLogicalUnit::Initialize() {
        spdlog::info("[ArithmeticAndLogicalUnit] Initialize() called...");

        spdlog::info("Subscribe to the ALU topic on the HerkusBus");
        herkus_bus_.Subscribe(Common::HerkusBusTopics::kAluRequestTopic, [this](const std::string& topic, const nlohmann::json& message_payload) {
            spdlog::debug("[ArithmeticAndLogicalUnit] Received message on topic {}: {}", topic, message_payload.dump());
            Common::ALU::AluRequestMessage alu_request_message = message_payload.get<Common::ALU::AluRequestMessage>();

            {
                spdlog::debug(
                    "[ArithmeticAndLogicalUnit] Pushing ALU request message to the queue: operation_code={}, acc={}, operand_b={}, "
                    "operation_sequence_number={}",
                    alu_request_message.operation_code, alu_request_message.acc, alu_request_message.operand_b, alu_request_message.operation_sequence_number);
                std::lock_guard<std::mutex> lock(alu_request_processing_thread_mutex_);
                alu_requests_queue_.push(alu_request_message);
            }

            spdlog::debug("[ArithmeticAndLogicalUnit] Notifying ALU processing loop about new request");
            alu_request_processing_condition_variable_.notify_one();
        });

        is_initialized_ = true;
        spdlog::debug("[ArithmeticAndLogicalUnit] is_initialized_ set to true");

        spdlog::info("[ArithmeticAndLogicalUnit] ArithmeticAndLogicalUnit initialized successfully");
        return true;
    }

    bool ArithmeticAndLogicalUnit::StartArithmeticAndLogicalUnit() {
        if (!is_initialized_) {
            spdlog::error("[ArithmeticAndLogicalUnit] Cannot start: not initialized");
            return false;
        }
        spdlog::info("[ArithmeticAndLogicalUnit] Starting Arithmetic and Logical Unit...");
        stop_alu_request_processing_loop_ = false;
        alu_thread_ = std::thread(&ArithmeticAndLogicalUnit::AluRequestsProcessingLoop, this);
        return true;
    }

    void ArithmeticAndLogicalUnit::StopArithmeticAndLogicalUnit() {
        spdlog::info("[ArithmeticAndLogicalUnit] Stopping Arithmetic and Logical Unit...");
        {
            std::lock_guard<std::mutex> lock(alu_request_processing_thread_mutex_);
            stop_alu_request_processing_loop_ = true;
        }
        alu_request_processing_condition_variable_.notify_one();
        if (alu_thread_.joinable()) {
            alu_thread_.join();
        }
    }

    bool ArithmeticAndLogicalUnit::GetIsInitialized() const {
        spdlog::warn("[ArithmeticAndLogicalUnit] GetIsInitialized called, returning {}", is_initialized_);
        return is_initialized_;
    }

    void ArithmeticAndLogicalUnit::AluRequestsProcessingLoop() {
        spdlog::info("[ArithmeticAndLogicalUnit] Starting ALU requests processing loop...");
        while (!stop_alu_request_processing_loop_) {
            Common::ALU::AluRequestMessage alu_request_message{};

            {  // protected by mutex
                std::unique_lock<std::mutex> lock(alu_request_processing_thread_mutex_);
                alu_request_processing_condition_variable_.wait(lock, [this] { return stop_alu_request_processing_loop_ || !alu_requests_queue_.empty(); });

                if (stop_alu_request_processing_loop_) {
                    return;
                }

                alu_request_message = alu_requests_queue_.front();
                alu_requests_queue_.pop();
            }  // protected by mutex

            Common::ALU::AluReplyMessage alu_request_result =
                alu_executor_->Execute(alu_request_message.operation_code, alu_request_message.acc, alu_request_message.operand_b);

            alu_request_result.operation_sequence_number = alu_request_message.operation_sequence_number;
            herkus_bus_.Publish(Common::HerkusBusTopics::kAluReplyTopic, Herkus::json(alu_request_result));
        }
    }

}  // namespace Arina4SoftwareModel::ArithmeticAndLogicalUnit