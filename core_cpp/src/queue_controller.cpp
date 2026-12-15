#include "koral/queue_controller.hpp"
#include <algorithm>

namespace koral {

QueueController::QueueController(uint32_t rng_seed) : rng_(rng_seed) {}

void QueueController::set_active_playlist(std::vector<uint64_t> track_ids) {
  playlist_ = std::move(track_ids);
  true_shuffle_bag_.clear();
}

void QueueController::set_play_mode(PlayMode mode) {
  mode_ = mode;
  if (mode_ != PlayMode::TrueShuffle) {
    true_shuffle_bag_.clear();
  }
}

void QueueController::enqueue_normal(uint64_t track_id) {
  normal_queue_.push_back(track_id);
}

void QueueController::enqueue_forced(uint64_t track_id) {
  forced_queue_.push_back(track_id);
}

void QueueController::clear_queues() {
  normal_queue_.clear();
  forced_queue_.clear();
}

bool QueueController::move_queue_item(size_t from_idx, size_t to_idx) {
  if (from_idx >= normal_queue_.size() || to_idx >= normal_queue_.size()) return false;
  uint64_t item = normal_queue_[from_idx];
  normal_queue_.erase(normal_queue_.begin() + static_cast<ptrdiff_t>(from_idx));
  normal_queue_.insert(normal_queue_.begin() + static_cast<ptrdiff_t>(to_idx), item);
  return true;
}

void QueueController::set_current_track(uint64_t track_id, const std::vector<Track> &) {
  if (current_track_id_.has_value() && *current_track_id_ != track_id) {
    history_.push_back(*current_track_id_);
  }
  current_track_id_ = track_id;
  ab_loop_.enabled = false;
}

bool QueueController::is_blocked(uint64_t track_id, const std::vector<Track> &library) const {
  for (const auto &t : library) {
    if (t.id == track_id) return t.blocked || t.missing;
  }
  return false;
}

std::string QueueController::track_album(uint64_t track_id, const std::vector<Track> &library) const {
  for (const auto &t : library) {
    if (t.id == track_id) return t.album;
  }
  return "";
}

void QueueController::rebuild_true_shuffle_bag(const std::vector<Track> &library) {
  true_shuffle_bag_.clear();
  for (uint64_t id : playlist_) {
    if (!is_blocked(id, library)) {
      true_shuffle_bag_.push_back(id);
    }
  }
  std::shuffle(true_shuffle_bag_.begin(), true_shuffle_bag_.end(), rng_);
}

std::optional<uint64_t> QueueController::advance_next(const std::vector<Track> &library) {
  auto record_and_return = [&](uint64_t next_id) -> std::optional<uint64_t> {
    if (current_track_id_.has_value()) {
      history_.push_back(*current_track_id_);
    }
    current_track_id_ = next_id;
    ab_loop_.enabled = false;
    return next_id;
  };

  /* 1. Forced queue always takes absolute priority */
  while (!forced_queue_.empty()) {
    uint64_t id = forced_queue_.front();
    forced_queue_.erase(forced_queue_.begin());
    if (!is_blocked(id, library)) return record_and_return(id);
  }

  /* 2. Repeat single track */
  if (mode_ == PlayMode::RepeatTrack && current_track_id_.has_value()) {
    return current_track_id_;
  }

  /* 3. Normal queue */
  while (!normal_queue_.empty()) {
    uint64_t id = normal_queue_.front();
    normal_queue_.erase(normal_queue_.begin());
    if (!is_blocked(id, library)) return record_and_return(id);
  }

  if (playlist_.empty()) return std::nullopt;

  /* 4. Mode-specific playlist traversal */
  if (mode_ == PlayMode::TrueShuffle) {
    if (true_shuffle_bag_.empty()) {
      rebuild_true_shuffle_bag(library);
      if (true_shuffle_bag_.empty()) return std::nullopt;
    }
    uint64_t next_id = true_shuffle_bag_.back();
    true_shuffle_bag_.pop_back();
    return record_and_return(next_id);
  }

  if (mode_ == PlayMode::Shuffle) {
    std::vector<uint64_t> candidates;
    for (uint64_t id : playlist_) {
      if (!is_blocked(id, library)) candidates.push_back(id);
    }
    if (candidates.empty()) return std::nullopt;
    std::uniform_int_distribution<size_t> dist(0, candidates.size() - 1);
    return record_and_return(candidates[dist(rng_)]);
  }

  if (mode_ == PlayMode::RepeatAlbum && current_track_id_.has_value()) {
    std::string cur_alb = track_album(*current_track_id_, library);
    std::vector<uint64_t> alb_tracks;
    for (uint64_t id : playlist_) {
      if (!is_blocked(id, library) && track_album(id, library) == cur_alb) {
        alb_tracks.push_back(id);
      }
    }
    if (!alb_tracks.empty()) {
      auto it = std::find(alb_tracks.begin(), alb_tracks.end(), *current_track_id_);
      if (it == alb_tracks.end() || std::next(it) == alb_tracks.end()) {
        return record_and_return(alb_tracks.front());
      }
      return record_and_return(*std::next(it));
    }
  }

  /* Sequential or RepeatPlaylist */
  size_t start_idx = 0;
  if (current_track_id_.has_value()) {
    auto it = std::find(playlist_.begin(), playlist_.end(), *current_track_id_);
    if (it != playlist_.end()) {
      start_idx = static_cast<size_t>(std::distance(playlist_.begin(), it)) + 1;
    }
  }

  for (size_t i = start_idx; i < playlist_.size(); ++i) {
    if (!is_blocked(playlist_[i], library)) {
      return record_and_return(playlist_[i]);
    }
  }

  if (mode_ == PlayMode::RepeatPlaylist || auto_queue_enabled_) {
    for (uint64_t id : playlist_) {
      if (!is_blocked(id, library)) return record_and_return(id);
    }
  }

  return std::nullopt;
}

std::optional<uint64_t> QueueController::step_previous() {
  if (history_.empty()) return std::nullopt;
  uint64_t prev = history_.back();
  history_.pop_back();
  current_track_id_ = prev;
  ab_loop_.enabled = false;
  return prev;
}

} // namespace koral
