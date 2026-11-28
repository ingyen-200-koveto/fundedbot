#pragma once

#include <atomic>
#include <cstdint>
#include <string>
#include <thread>

namespace rr {

// Thread-safe status block updated by the main thread each frame;
// read by the mobile HTTP server thread.
struct MobileStatus {
    std::atomic<bool> esp_enabled{false};
    std::atomic<bool> aim_enabled{false};
    std::atomic<bool> noclip_enabled{false};
    std::atomic<bool> freecam_enabled{false};
    std::atomic<float> fps{0.0f};
    std::atomic<int> ent_count{0};

    // Toggle requests written by the HTTP thread, consumed by the main thread.
    std::atomic<bool> toggle_esp{false};
    std::atomic<bool> toggle_aim{false};
    std::atomic<bool> toggle_noclip{false};
    std::atomic<bool> toggle_freecam{false};
};

class MobileServer {
public:
    MobileServer() = default;
    ~MobileServer() { Stop(); }

    bool Start(int port, MobileStatus& status, std::string& error);
    void Stop();
    bool Running() const { return running_.load(); }
    std::string GetUrl() const { return url_; }

private:
    static void ThreadFunc(MobileServer* self, MobileStatus* status, int port);

    std::thread thread_;
    std::atomic<bool> running_{false};
    std::atomic<bool> stop_requested_{false};
    std::string url_;
};

// Apply pending mobile toggles from the status block to settings.
// Call once per frame from the main thread.
void ApplyMobileToggles(struct Settings& settings, MobileStatus& status);

// Update the mobile status block from the current settings/state.
void UpdateMobileStatus(const struct Settings& settings, MobileStatus& status,
                        float fps, int ent_count);

}  // namespace rr
