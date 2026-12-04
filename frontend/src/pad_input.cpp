// The on-screen pad's shared state (pad_input.hpp): the Android app writes it, the frontend reads it.
#include "pad_input.hpp"

namespace ntr::pad {
std::atomic<uint32_t> held{0};
std::atomic<uint32_t> pressed{0};
std::atomic<bool> blow{false};
std::atomic<bool> blow_sample{false};
std::atomic<bool> lid{false};
std::atomic<int> show{-1};
std::atomic<int> smooth{-1};
std::atomic<bool> fps{false};
std::atomic<int> fps_corner{1};
std::atomic<int> stretch{-1};
std::atomic<int> game_fps10{0};
std::atomic<int> state_save{0};
std::atomic<int> state_load{0};
std::atomic<int> video{-1};
std::atomic<bool> gpu_failed{false};
std::atomic<bool> resume_request{false};
std::atomic<int> stick_x{0}, stick_y{0};
std::atomic<int> stick_mode{-1};
std::atomic<int> textures{-1};
std::atomic<int> fixes{-1};
std::atomic<int> interpolate{-1};
std::atomic<int> compute{-1};
std::atomic<bool> compute_failed{false};
std::atomic<bool> resume_done{false};
std::atomic<int> wide_mode{-1};
std::atomic<int> hd_text{-1};
std::atomic<int> subtitles{-1};
std::atomic<int> pad_play{-1};
std::atomic<int> pad_mode{-1};
std::mutex pad_map_mutex;
std::string pad_map_text;
std::atomic<bool> pad_map_new{false};
std::atomic<bool> unpaced{false};  // developer option (testing only): no frame limit
std::atomic<int> map_x{0}, map_y{0}, map_w{0}, map_h{0};
std::atomic<bool> map_hidden{false};
std::atomic<int> map_dy{0};
}  // namespace ntr::pad
