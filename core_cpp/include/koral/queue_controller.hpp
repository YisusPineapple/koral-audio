#pragma once

#include "koral/track.hpp"
#include <cstdint>
#include <optional>
#include <random>
#include <vector>

namespace koral {

enum class PlayMode {
  Sequential,
  Shuffle,
  TrueShuffle,
  RepeatTrack,
  RepeatAlbum,
  ShuffleAlbums,
  RepeatPlaylist
};

struct AbLoop {
  bool enabled = false;
  uint64_t a_ms = 0;
  uint64_t b_ms = 0;

  bool should_loop_at(uint64_t pos_ms) const {
    return enabled && b_ms > a_ms && pos_ms >= b_ms;
  }
};

class QueueController {
public:
  explicit QueueController(uint32_t rng_seed = 0x5441554E);

  void set_active_playlist(std::vector<uint64_t> track_ids);
  void set_play_mode(PlayMode mode);
  PlayMode play_mode() const { return mode_; }

  /* Normal queue vs forced priority queue (independent normal vs forced priority queue semantics) */
  void enqueue_normal(uint64_t track_id);
  void enqueue_forced(uint64_t track_id);
  void clear_queues();
  bool move_queue_item(size_t from_idx, size_t to_idx);

  const std::vector<uint64_t> &normal_queue() const { return normal_queue_; }
  const std::vector<uint64_t> &forced_queue() const { return forced_queue_; }

  void set_current_track(uint64_t track_id, const std::vector<Track> &library);
  std::optional<uint64_t> current_track() const { return current_track_id_; }

  /* Returns next track ID respecting forced queue, normal queue, blocked tracks, and play mode */
  std::optional<uint64_t> advance_next(const std::vector<Track> &library);
  std::optional<uint64_t> step_previous();

  /* A-B section loop & auto-queue */
  AbLoop &ab_loop() { return ab_loop_; }
  const AbLoop &ab_loop() const { return ab_loop_; }
  void set_auto_queue(bool enabled) { auto_queue_enabled_ = enabled; }

private:
  bool is_blocked(uint64_t track_id, const std::vector<Track> &library) const;
  std::string track_album(uint64_t track_id, const std::vector<Track> &library) const;
  void rebuild_true_shuffle_bag(const std::vector<Track> &library);

  PlayMode mode_ = PlayMode::Sequential;
  std::vector<uint64_t> playlist_;
  std::vector<uint64_t> normal_queue_;
  std::vector<uint64_t> forced_queue_;
  std::vector<uint64_t> history_;
  std::vector<uint64_t> true_shuffle_bag_;
  std::optional<uint64_t> current_track_id_;
  AbLoop ab_loop_;
  bool auto_queue_enabled_ = false;
  std::mt19937 rng_;
};

} // namespace koral
