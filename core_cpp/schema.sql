-- Offline SQLite schema for Koral Audio (replaces Pickle state.p for O(1) indexed queries)
PRAGMA journal_mode = WAL;
PRAGMA synchronous = NORMAL;
PRAGMA foreign_keys = ON;

CREATE TABLE IF NOT EXISTS tracks (
  id INTEGER PRIMARY KEY AUTOINCREMENT,
  path TEXT NOT NULL UNIQUE,
  filename TEXT NOT NULL,
  extension TEXT NOT NULL,
  folder TEXT NOT NULL,
  title TEXT NOT NULL DEFAULT '',
  artist TEXT NOT NULL DEFAULT '',
  album TEXT NOT NULL DEFAULT '',
  album_artist TEXT NOT NULL DEFAULT '',
  composer TEXT NOT NULL DEFAULT '',
  genre TEXT NOT NULL DEFAULT '',
  label TEXT NOT NULL DEFAULT '',
  copyright TEXT NOT NULL DEFAULT '',
  upc_barcode TEXT NOT NULL DEFAULT '',
  catalog_number TEXT NOT NULL DEFAULT '',
  remixer TEXT NOT NULL DEFAULT '',
  language TEXT NOT NULL DEFAULT '',
  comment TEXT NOT NULL DEFAULT '',
  release_type TEXT NOT NULL DEFAULT 'Unspecified',
  explicit_status TEXT NOT NULL DEFAULT 'Unspecified',
  release_date TEXT NOT NULL DEFAULT '',
  isrc TEXT NOT NULL DEFAULT '',
  track_number INTEGER NOT NULL DEFAULT 0,
  total_tracks INTEGER NOT NULL DEFAULT 0,
  disc_number INTEGER NOT NULL DEFAULT 0,
  total_discs INTEGER NOT NULL DEFAULT 0,
  duration_ms INTEGER NOT NULL DEFAULT 0,
  bitrate_kbps INTEGER NOT NULL DEFAULT 0,
  sample_rate INTEGER NOT NULL DEFAULT 44100,
  bit_depth INTEGER NOT NULL DEFAULT 16,
  channels INTEGER NOT NULL DEFAULT 2,
  lyrics_plain TEXT NOT NULL DEFAULT '',
  lyrics_synced TEXT NOT NULL DEFAULT '',
  cover_hash TEXT NOT NULL DEFAULT '',
  rg_track_gain REAL NOT NULL DEFAULT 0.0,
  rg_track_peak REAL NOT NULL DEFAULT 1.0,
  rg_album_gain REAL NOT NULL DEFAULT 0.0,
  rg_album_peak REAL NOT NULL DEFAULT 1.0,
  mbid_track TEXT NOT NULL DEFAULT '',
  mbid_album TEXT NOT NULL DEFAULT '',
  mbid_artist TEXT NOT NULL DEFAULT '',
  play_count INTEGER NOT NULL DEFAULT 0,
  skip_count INTEGER NOT NULL DEFAULT 0,
  rating INTEGER NOT NULL DEFAULT 0,
  loved INTEGER NOT NULL DEFAULT 0,
  blocked INTEGER NOT NULL DEFAULT 0,
  missing INTEGER NOT NULL DEFAULT 0,
  cue_sheet_path TEXT NOT NULL DEFAULT '',
  start_ms INTEGER NOT NULL DEFAULT 0,
  end_ms INTEGER NOT NULL DEFAULT 0,
  source_type INTEGER NOT NULL DEFAULT 0,
  content_fingerprint TEXT NOT NULL DEFAULT ''
);

CREATE INDEX IF NOT EXISTS idx_tracks_artist ON tracks(artist);
CREATE INDEX IF NOT EXISTS idx_tracks_album ON tracks(album);
CREATE INDEX IF NOT EXISTS idx_tracks_genre ON tracks(genre);
CREATE INDEX IF NOT EXISTS idx_tracks_fp ON tracks(content_fingerprint);

CREATE TABLE IF NOT EXISTS artists (
  id INTEGER PRIMARY KEY AUTOINCREMENT,
  canonical_name TEXT NOT NULL UNIQUE,
  normalized_name TEXT NOT NULL
);

CREATE TABLE IF NOT EXISTS track_artists (
  track_id INTEGER NOT NULL REFERENCES tracks(id) ON DELETE CASCADE,
  artist_id INTEGER NOT NULL REFERENCES artists(id) ON DELETE CASCADE,
  role TEXT NOT NULL DEFAULT 'primary', -- 'primary' | 'featured' | 'composer' | 'remixer'
  PRIMARY KEY (track_id, artist_id, role)
);

CREATE TABLE IF NOT EXISTS genres (
  id INTEGER PRIMARY KEY AUTOINCREMENT,
  name TEXT NOT NULL UNIQUE
);

CREATE TABLE IF NOT EXISTS track_genres (
  track_id INTEGER NOT NULL REFERENCES tracks(id) ON DELETE CASCADE,
  genre_id INTEGER NOT NULL REFERENCES genres(id) ON DELETE CASCADE,
  PRIMARY KEY (track_id, genre_id)
);

CREATE TABLE IF NOT EXISTS track_metadata_overrides (
  track_id INTEGER NOT NULL REFERENCES tracks(id) ON DELETE CASCADE,
  field_name TEXT NOT NULL,
  override_value TEXT NOT NULL,
  provenance TEXT NOT NULL DEFAULT 'user_override',
  updated_at INTEGER NOT NULL DEFAULT 0,
  PRIMARY KEY (track_id, field_name)
);

-- Pre-computed offline acoustic characteristics for the Adaptive Transition Engine (never computed mid-playback)
CREATE TABLE IF NOT EXISTS audio_features (
  track_id INTEGER PRIMARY KEY REFERENCES tracks(id) ON DELETE CASCADE,
  leading_silence_ms INTEGER NOT NULL DEFAULT 0,
  trailing_silence_ms INTEGER NOT NULL DEFAULT 0,
  low_energy_tail_ms INTEGER NOT NULL DEFAULT 0,
  abrupt_ending INTEGER NOT NULL DEFAULT 0,
  progressive_intro INTEGER NOT NULL DEFAULT 0,
  has_reverb_tail INTEGER NOT NULL DEFAULT 0,
  integrated_lufs REAL NOT NULL DEFAULT -14.0,
  precomputed_bpm REAL NOT NULL DEFAULT 0.0,
  musical_key TEXT NOT NULL DEFAULT '',
  analyzed_at INTEGER NOT NULL DEFAULT 0
);

CREATE TABLE IF NOT EXISTS listening_sessions (
  id INTEGER PRIMARY KEY AUTOINCREMENT,
  started_at INTEGER NOT NULL,
  ended_at INTEGER NOT NULL DEFAULT 0,
  profile_id TEXT NOT NULL DEFAULT 'default'
);

CREATE TABLE IF NOT EXISTS listening_events (
  id INTEGER PRIMARY KEY AUTOINCREMENT,
  track_id INTEGER NOT NULL REFERENCES tracks(id) ON DELETE CASCADE,
  session_id INTEGER REFERENCES listening_sessions(id) ON DELETE SET NULL,
  started_at INTEGER NOT NULL,
  listened_ms INTEGER NOT NULL,
  track_duration_ms INTEGER NOT NULL,
  qualified_play INTEGER NOT NULL DEFAULT 0,
  skipped INTEGER NOT NULL DEFAULT 0,
  seek_backward_count INTEGER NOT NULL DEFAULT 0,
  profile_id TEXT NOT NULL DEFAULT 'default'
);

CREATE INDEX IF NOT EXISTS idx_event_track_time ON listening_events(track_id, started_at);
CREATE INDEX IF NOT EXISTS idx_event_time ON listening_events(started_at);
CREATE INDEX IF NOT EXISTS idx_event_session ON listening_events(session_id);

CREATE TABLE IF NOT EXISTS playlists (
  id INTEGER PRIMARY KEY AUTOINCREMENT,
  name TEXT NOT NULL,
  is_smart INTEGER NOT NULL DEFAULT 0,
  smart_dsl TEXT NOT NULL DEFAULT ''
);

CREATE TABLE IF NOT EXISTS playlist_items (
  playlist_id INTEGER NOT NULL REFERENCES playlists(id) ON DELETE CASCADE,
  position INTEGER NOT NULL,
  track_id INTEGER NOT NULL REFERENCES tracks(id) ON DELETE CASCADE,
  PRIMARY KEY (playlist_id, position)
);
