// SPDX-FileCopyrightText: Copyright 2025 shadPS4 Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "common/path_util.h"
#include "common/singleton.h"
#include "common/types.h"

#include <algorithm>
#include <atomic>
#include <fstream>
#include <functional>
#include <thread>
#include <vector>

namespace Storage {

enum class BlobType : u32 {
    ShaderMeta,
    ShaderBinary,
    PipelineKey,
    ShaderProfile,
};

// D1 FORK-LOCAL: reads files on several threads and drops the data, so the OS already has each file
// in memory when the preload gets to it. Destruction stops and joins the threads.
class ReadAhead {
public:
    explicit ReadAhead(std::vector<std::filesystem::path>&& files_) : files{std::move(files_)} {
        if (files.empty()) {
            return;
        }
        const u32 num_threads = std::clamp(std::thread::hardware_concurrency(), 4u, 16u);
        for (u32 i = 0; i < num_threads; ++i) {
            threads.emplace_back([this](const std::stop_token& stoken) { Run(stoken); });
        }
    }

    /// Cancels what is left and returns the number of files read.
    size_t Stop() {
        for (auto& thread : threads) {
            thread.request_stop();
        }
        for (auto& thread : threads) {
            if (thread.joinable()) {
                thread.join();
            }
        }
        return num_read;
    }

    [[nodiscard]] size_t NumThreads() const {
        return threads.size();
    }

private:
    void Run(const std::stop_token& stoken) {
        std::vector<char> buffer(64 * 1024);
        while (!stoken.stop_requested()) {
            const size_t index = next_file++;
            if (index >= files.size()) {
                return;
            }
            std::ifstream file{files[index], std::ios::binary};
            if (!file) {
                continue;
            }
            while (!stoken.stop_requested() && file.read(buffer.data(), buffer.size())) {
            }
            ++num_read;
        }
    }

    const std::vector<std::filesystem::path> files;
    std::atomic<size_t> next_file{};
    std::atomic<size_t> num_read{};
    std::vector<std::jthread> threads; // Last, so they are joined before the rest is destroyed
};

class DataBase {
public:
    static DataBase& Instance() {
        return *Common::Singleton<DataBase>::Instance();
    }

    void Open();
    void Close();
    [[nodiscard]] bool IsOpened() const {
        return opened;
    }
    void FinishPreload();

    bool Save(BlobType type, const std::string& name, std::vector<u8>&& data);
    bool Save(BlobType type, const std::string& name, std::vector<u32>&& data);

    void Load(BlobType type, const std::string& name, std::vector<u8>& data);
    void Load(BlobType type, const std::string& name, std::vector<u32>& data);

    /// Returns the cache's files (none when it is an archive) and sets how many it holds.
    std::vector<std::filesystem::path> ListFiles(size_t& num_files);

    /// Deletes what is saved, all but the profile. False: some of it is still there.
    bool Clear();

    void ForEachBlob(BlobType type, const std::function<void(std::vector<u8>&& data)>& func);

private:
    std::jthread io_worker{};
    std::filesystem::path cache_path{};
    bool opened{};
};

} // namespace Storage
