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

#include "Memory/ROM/RomController.h"

#include "Common/HerkusBusTopics.h"
#include "Common/Memory/CommonMemory.h"
#include "spdlog/spdlog.h"

namespace Arina4SoftwareModel::ROM {
    RomController::RomController() : RomController(Herkus::HerkusBus::getInstance(), std::make_unique<Rom>(Common::Memory::kRomSize)) {}

    RomController::RomController(Herkus::IHerkusBus& herkus_bus, std::unique_ptr<Rom> rom)
        : is_initialized_{false},
          stop_rom_controller_loop_{false},
          rom_controller_thread_{},
          rom_cache_mutex_{},
          rom_cache_condition_variable_{},
          herkus_bus_{herkus_bus},
          rom_cache_{},
          rom_{std::move(rom)} {}

    bool RomController::Initialize() {
        spdlog::info("[RomController] Initialize() called...");

        spdlog::info("[RomController] Subscribe to the ROM request topic on the HerkusBus");
        herkus_bus_.Subscribe(Common::HerkusBusTopics::kRomRequestTopic, [this](const std::string& topic, const nlohmann::json& message_payload) {
            spdlog::debug("[RomController] Received message on topic {}: {}", topic, message_payload.dump());
            Common::Memory::DataByteMessage data_byte_message = message_payload.get<Common::Memory::DataByteMessage>();

            {  // protected by mutex
                std::lock_guard<std::mutex> lock(rom_cache_mutex_);
                rom_cache_.push(data_byte_message);
            }  // protected by mutex

            spdlog::debug("[RomController] Notifying ROM processing loop about new data byte message");
            rom_cache_condition_variable_.notify_one();
        });

        is_initialized_ = true;
        spdlog::debug("[RomController] is_initialized_ set to true");

        spdlog::info("[RomController] RomController initialized successfully");
        return true;
    }

    bool RomController::StartRomController() {
        if (!is_initialized_) {
            spdlog::error("[RomController] Cannot start: not initialized");
            return false;
        }

        spdlog::info("[RomController] Starting ROM controller...");
        stop_rom_controller_loop_ = false;
        rom_controller_thread_ = std::thread(&RomController::RomControllerLoop, this);
        return true;
    }

    void RomController::StopRomController() {
        spdlog::info("[RomController] Stopping ROM controller...");
        {
            std::lock_guard<std::mutex> lock(rom_cache_mutex_);
            stop_rom_controller_loop_ = true;
        }

        rom_cache_condition_variable_.notify_one();
        if (rom_controller_thread_.joinable()) {
            rom_controller_thread_.join();
        }
        spdlog::info("[RomController] ROM controller stopped.");
    }

    void RomController::RomControllerLoop() {
        spdlog::info("[RomController] Starting ROM controller processing loop...");

        while (true) {
            Common::Memory::DataByteMessage data_byte_message{};

            {  // protected by mutex
                std::unique_lock<std::mutex> lock(rom_cache_mutex_);
                rom_cache_condition_variable_.wait(lock, [this] { return stop_rom_controller_loop_ || !rom_cache_.empty(); });

                if (stop_rom_controller_loop_) {
                    return;
                }

                data_byte_message = rom_cache_.front();
                rom_cache_.pop();
            }  // protected by mutex

            switch (data_byte_message.operation) {
                case Common::Memory::MemoryOperation::Write:
                    data_byte_message.success = rom_->Write(data_byte_message.offset, data_byte_message.value);
                    break;
                case Common::Memory::MemoryOperation::Read: {
                    const auto read_byte = rom_->Read(data_byte_message.offset);
                    data_byte_message.success = read_byte.has_value();
                    if (read_byte) {
                        data_byte_message.value = *read_byte;
                    }
                    break;
                }
                default:
                    data_byte_message.success = false;
                    spdlog::error("[RomController] Unsupported memory operation");
                    break;
            }

            herkus_bus_.Publish(Common::HerkusBusTopics::kRomReplyTopic, Herkus::json(data_byte_message));
        }
    }

    bool RomController::LoadImageToRom(const std::vector<std::uint8_t>& memory_image) {
        spdlog::trace("[RomController] Loading memory image to ROM...");
        return rom_->LoadMemoryImage(memory_image);
    }
}  // namespace Arina4SoftwareModel::ROM