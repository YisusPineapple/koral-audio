#include "koral/smart_playlist.hpp"
#include <algorithm>
#include <cctype>
#include <sstream>
#include <unordered_set>

namespace koral {

static std::string to_lower(std::string s) {
  std::transform(s.begin(), s.end(), s.begin(),
                 [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  return s;
}

enum class SmartFieldId { Unknown, Artist, Album, Title, Genre, Date, Folder, Ext };

static SmartFieldId parse_field_id(const std::string &f) {
  std::string lf = to_lower(f);
  if (lf == "artist") return SmartFieldId::Artist;
  if (lf == "album") return SmartFieldId::Album;
  if (lf == "title") return SmartFieldId::Title;
  if (lf == "genre") return SmartFieldId::Genre;
  if (lf == "date" || lf == "year") return SmartFieldId::Date;
  if (lf == "folder") return SmartFieldId::Folder;
  if (lf == "ext" || lf == "extension") return SmartFieldId::Ext;
  return SmartFieldId::Unknown;
}

static const std::string &field_value(const Track &t, SmartFieldId fid) {
  static const std::string kEmpty;
  switch (fid) {
    case SmartFieldId::Artist: return t.artist;
    case SmartFieldId::Album: return t.album;
    case SmartFieldId::Title: return t.title;
    case SmartFieldId::Genre: return t.genre;
    case SmartFieldId::Date: return t.date;
    case SmartFieldId::Folder: return t.folder;
    case SmartFieldId::Ext: return t.extension;
    case SmartFieldId::Unknown: return kEmpty;
  }
  return kEmpty;
}

static bool ci_contains_lower(const std::string &haystack, const std::string &lower_needle) {
  if (lower_needle.empty()) return true;
  return to_lower(haystack).find(lower_needle) != std::string::npos;
}

std::vector<const Track *> SmartPlaylistEngine::evaluate(const SmartPlaylistSpec &spec,
                                                         const std::vector<Track> &library) {
  std::vector<const Track *> pool;
  std::unordered_set<uint64_t> seen;

  auto add_unique = [&](const Track &t) {
    if (seen.insert(t.id).second) {
      pool.push_back(&t);
    }
  };

  for (const auto &rule : spec.rules) {
    switch (rule.op) {
      case SmartOp::SourceAllLocal:
        pool.clear();
        seen.clear();
        for (const auto &t : library) {
          if (!t.missing) add_unique(t);
        }
        break;
      case SmartOp::SourceLoved:
        pool.clear();
        seen.clear();
        for (const auto &t : library) {
          if (t.loved && !t.missing) add_unique(t);
        }
        break;
      case SmartOp::SourceArtist: {
        const std::string lower_val = to_lower(rule.value);
        pool.clear();
        seen.clear();
        for (const auto &t : library) {
          if (ci_contains_lower(t.artist, lower_val) && !t.missing) add_unique(t);
        }
        break;
      }
      case SmartOp::AddGenre: {
        const std::string lower_val = to_lower(rule.value);
        for (const auto &t : library) {
          if (ci_contains_lower(t.genre, lower_val) && !t.missing) add_unique(t);
        }
        break;
      }
      case SmartOp::FilterEquals: {
        const SmartFieldId fid = parse_field_id(rule.field);
        const std::string lower_val = to_lower(rule.value);
        pool.erase(std::remove_if(pool.begin(), pool.end(), [&](const Track *t) {
          return to_lower(field_value(*t, fid)) != lower_val;
        }), pool.end());
        break;
      }
      case SmartOp::FilterContains: {
        const SmartFieldId fid = parse_field_id(rule.field);
        const std::string lower_val = to_lower(rule.value);
        pool.erase(std::remove_if(pool.begin(), pool.end(), [&](const Track *t) {
          return !ci_contains_lower(field_value(*t, fid), lower_val);
        }), pool.end());
        break;
      }
      case SmartOp::FilterMinRating:
        pool.erase(std::remove_if(pool.begin(), pool.end(), [&](const Track *t) {
          return static_cast<int64_t>(t->rating) < rule.num_value;
        }), pool.end());
        break;
      case SmartOp::FilterMaxPlayCount:
        pool.erase(std::remove_if(pool.begin(), pool.end(), [&](const Track *t) {
          return static_cast<int64_t>(t->play_count) > rule.num_value;
        }), pool.end());
        break;
      case SmartOp::FilterLosslessOnly:
        pool.erase(std::remove_if(pool.begin(), pool.end(), [](const Track *t) {
          return !t->is_lossless();
        }), pool.end());
        break;
      case SmartOp::FilterExcludeBlocked:
        pool.erase(std::remove_if(pool.begin(), pool.end(), [](const Track *t) {
          return t->blocked;
        }), pool.end());
        break;
      case SmartOp::SortBy: {
        auto cmp_less = [&](const Track *x, const Track *y) -> bool {
          switch (rule.sort_field) {
            case SortField::Title: return x->title < y->title;
            case SortField::Artist: return x->artist < y->artist;
            case SortField::Album: return x->album < y->album;
            case SortField::Date: return x->date < y->date;
            case SortField::Rating: return x->rating < y->rating;
            case SortField::PlayCount: return x->play_count < y->play_count;
            case SortField::DurationMs: return x->duration_ms < y->duration_ms;
            case SortField::TrackNumber: return x->track_number < y->track_number;
          }
          return false;
        };
        std::sort(pool.begin(), pool.end(), [&](const Track *a, const Track *b) {
          return rule.descending ? cmp_less(b, a) : cmp_less(a, b);
        });
        break;
      }
      case SmartOp::LimitCount:
        if (rule.num_value >= 0 && static_cast<size_t>(rule.num_value) < pool.size()) {
          pool.resize(static_cast<size_t>(rule.num_value));
        }
        break;
    }
  }
  return pool;
}

SmartPlaylistSpec SmartPlaylistEngine::parse_dsl(const std::string &name, const std::string &script) {
  SmartPlaylistSpec spec;
  spec.name = name;
  std::istringstream iss(script);
  std::string line;
  while (std::getline(iss, line)) {
    std::istringstream ls(line);
    std::string cmd;
    ls >> cmd;
    std::string lcmd = to_lower(cmd);
    if (lcmd.empty() || lcmd[0] == '#') continue;

    SmartRule r;
    if (lcmd == "source") {
      std::string kind;
      ls >> kind;
      std::string lkind = to_lower(kind);
      if (lkind == "loved") r.op = SmartOp::SourceLoved;
      else if (lkind == "artist") {
        r.op = SmartOp::SourceArtist;
        std::getline(ls >> std::ws, r.value);
      } else {
        r.op = SmartOp::SourceAllLocal;
      }
      spec.rules.push_back(std::move(r));
    } else if (lcmd == "add") {
      std::string kind;
      ls >> kind;
      if (to_lower(kind) == "genre") {
        r.op = SmartOp::AddGenre;
        std::getline(ls >> std::ws, r.value);
        spec.rules.push_back(std::move(r));
      }
    } else if (lcmd == "filter") {
      std::string arg;
      ls >> arg;
      std::string larg = to_lower(arg);
      if (larg == "lossless") {
        r.op = SmartOp::FilterLosslessOnly;
      } else if (larg == "unblocked") {
        r.op = SmartOp::FilterExcludeBlocked;
      } else if (larg == "min_rating") {
        r.op = SmartOp::FilterMinRating;
        ls >> r.num_value;
      } else if (larg == "max_plays") {
        r.op = SmartOp::FilterMaxPlayCount;
        ls >> r.num_value;
      } else if (larg == "contains") {
        r.op = SmartOp::FilterContains;
        ls >> r.field;
        std::getline(ls >> std::ws, r.value);
      } else if (larg == "equals") {
        r.op = SmartOp::FilterEquals;
        ls >> r.field;
        std::getline(ls >> std::ws, r.value);
      }
      spec.rules.push_back(std::move(r));
    } else if (lcmd == "sort") {
      std::string field, dir;
      ls >> field >> dir;
      r.op = SmartOp::SortBy;
      std::string lf = to_lower(field);
      if (lf == "rating") r.sort_field = SortField::Rating;
      else if (lf == "plays") r.sort_field = SortField::PlayCount;
      else if (lf == "date") r.sort_field = SortField::Date;
      else if (lf == "artist") r.sort_field = SortField::Artist;
      else if (lf == "album") r.sort_field = SortField::Album;
      else if (lf == "duration") r.sort_field = SortField::DurationMs;
      else r.sort_field = SortField::Title;
      r.descending = (to_lower(dir) == "desc");
      spec.rules.push_back(std::move(r));
    } else if (lcmd == "limit") {
      r.op = SmartOp::LimitCount;
      ls >> r.num_value;
      spec.rules.push_back(std::move(r));
    }
  }
  return spec;
}

} // namespace koral
