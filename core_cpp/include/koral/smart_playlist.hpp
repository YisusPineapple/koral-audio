#pragma once

#include "koral/track.hpp"
#include <cstdint>
#include <string>
#include <vector>

namespace koral {

enum class SmartOp {
  SourceAllLocal,
  SourceLoved,
  SourceArtist,
  AddGenre,
  FilterEquals,
  FilterContains,
  FilterMinRating,
  FilterMaxPlayCount,
  FilterLosslessOnly,
  FilterExcludeBlocked,
  SortBy,
  LimitCount
};

enum class SortField {
  Title,
  Artist,
  Album,
  Date,
  Rating,
  PlayCount,
  DurationMs,
  TrackNumber
};

struct SmartRule {
  SmartOp op = SmartOp::SourceAllLocal;
  std::string field;
  std::string value;
  int64_t num_value = 0;
  SortField sort_field = SortField::Title;
  bool descending = false;
};

struct SmartPlaylistSpec {
  std::string name;
  std::vector<SmartRule> rules;
};

class SmartPlaylistEngine {
public:
  static std::vector<const Track *> evaluate(const SmartPlaylistSpec &spec,
                                             const std::vector<Track> &library);
  static SmartPlaylistSpec parse_dsl(const std::string &name, const std::string &script);
};

} // namespace koral
