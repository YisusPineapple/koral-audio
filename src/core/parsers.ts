export type LyricFormat = 'Plain' | 'Lrc' | 'EnhancedLrc' | 'Srlc';

export interface LyricWord {
  startMs: number;
  durationMs: number;
  text: string;
}

export interface LyricLine {
  startMs: number;
  plainText: string;
  words: LyricWord[];
}

export interface LrcDocument {
  title: string;
  artist: string;
  album: string;
  offsetMs: number;
  format: LyricFormat;
  isWordSynced: boolean;
  lines: LyricLine[];
}

export interface CueTrackEntry {
  trackNumber: number;
  title: string;
  performer: string;
  isrc: string;
  fileRef: string;
  index00Ms: number;
  hasIndex00: boolean;
  index01Ms: number;
  endMs: number;
}

export interface CueSheet {
  albumTitle: string;
  albumPerformer: string;
  genre: string;
  date: string;
  catalog: string;
  tracks: CueTrackEntry[];
}

function parseTagTime(ts: string): number | null {
  const m = ts.trim().match(/^(\d+):(\d{1,2})(?:[.:](\d+))?$/);
  if (!m) return null;
  const mins = Number.parseInt(m[1], 10);
  const secs = Number.parseInt(m[2], 10);
  const fracRaw = m[3] ?? '0';
  let fracMs = 0;
  if (fracRaw.length === 1) fracMs = Number.parseInt(fracRaw, 10) * 100;
  else if (fracRaw.length === 2) fracMs = Number.parseInt(fracRaw, 10) * 10;
  else fracMs = Number.parseInt(fracRaw.slice(0, 3), 10);
  return mins * 60000 + secs * 1000 + fracMs;
}

function stripWordTags(body: string): string {
  return body
    .replace(/<(\d+:\d{1,2}(?:[.:]\d+)?)(?:-(\d+:\d{1,2}(?:[.:]\d+)?))?>/g, '')
    .replace(/\{\d+,\d+\}/g, '');
}

function parseEnhancedWords(body: string, defaultStart: number): { words: LyricWord[]; hasSyllableDur: boolean } {
  const words: LyricWord[] = [];
  let hasSyllableDur = false;
  const regex = /(<[^>]+>|\{\d+,\d+\})([^<{]*)/g;
  let match: RegExpExecArray | null;
  let lastIndex = 0;

  while ((match = regex.exec(body)) !== null) {
    if (match.index > lastIndex && words.length === 0) {
      words.push({ startMs: defaultStart, durationMs: 0, text: body.slice(lastIndex, match.index) });
    }
    const token = match[1];
    const text = match[2];
    if (token.startsWith('{')) {
      const inner = token.slice(1, -1).split(',');
      const startMs = Number.parseInt(inner[0], 10) || 0;
      const durationMs = Number.parseInt(inner[1], 10) || 0;
      hasSyllableDur = true;
      words.push({ startMs, durationMs, text });
    } else {
      const inner = token.slice(1, -1);
      const ms = parseTagTime(inner);
      if (ms !== null) {
        words.push({ startMs: ms, durationMs: 0, text });
      }
    }
    lastIndex = regex.lastIndex;
  }
  return { words, hasSyllableDur };
}

export function parseLrcDocument(lrcText: string): LrcDocument {
  const doc: LrcDocument = {
    title: '',
    artist: '',
    album: '',
    offsetMs: 0,
    format: 'Plain',
    isWordSynced: false,
    lines: [],
  };

  let anyTimedLine = false;
  let anySyllableDur = false;

  for (const rawLine of lrcText.split(/\r?\n/)) {
    const line = rawLine.trim();
    if (!line) continue;

    const lineTimes: number[] = [];
    let rest = line;
    let metaOnly = false;

    while (rest.startsWith('[')) {
      const close = rest.indexOf(']');
      if (close === -1) break;
      const tag = rest.slice(1, close);
      const ms = parseTagTime(tag);
      if (ms !== null) {
        lineTimes.push(ms);
        rest = rest.slice(close + 1);
      } else {
        const colon = tag.indexOf(':');
        if (colon !== -1) {
          const k = tag.slice(0, colon).toLowerCase();
          const v = tag.slice(colon + 1);
          if (k === 'ti') doc.title = v;
          else if (k === 'ar') doc.artist = v;
          else if (k === 'al') doc.album = v;
          else if (k === 'offset') doc.offsetMs = Number.parseInt(v, 10) || 0;
          metaOnly = true;
          rest = rest.slice(close + 1);
        } else {
          break;
        }
      }
    }

    if (lineTimes.length === 0) {
      if (!metaOnly) doc.lines.push({ startMs: 0, plainText: line, words: [] });
      continue;
    }

    anyTimedLine = true;
    const plainText = stripWordTags(rest);
    for (const t of lineTimes) {
      const parsed = rest.includes('<') || rest.includes('{') ? parseEnhancedWords(rest, t) : { words: [], hasSyllableDur: false };
      if (parsed.words.length > 0) doc.isWordSynced = true;
      if (parsed.hasSyllableDur) anySyllableDur = true;
      doc.lines.push({ startMs: t, plainText, words: parsed.words });
    }
  }

  doc.lines.sort((a, b) => a.startMs - b.startMs);
  doc.format = anySyllableDur ? 'Srlc' : doc.isWordSynced ? 'EnhancedLrc' : anyTimedLine ? 'Lrc' : 'Plain';
  return doc;
}

export function activeLyricAt(doc: LrcDocument, positionMs: number, customOffsetMs = 0): { lineIndex: number; wordIndex: number } {
  if (doc.lines.length === 0) return { lineIndex: -1, wordIndex: -1 };
  const effective = Math.max(0, positionMs - doc.offsetMs - customOffsetMs);
  let lineIndex = -1;
  for (let i = 0; i < doc.lines.length; i++) {
    if (doc.lines[i].startMs <= effective) lineIndex = i;
    else break;
  }
  let wordIndex = -1;
  if (lineIndex >= 0) {
    const words = doc.lines[lineIndex].words;
    for (let w = 0; w < words.length; w++) {
      if (words[w].startMs <= effective) wordIndex = w;
      else break;
    }
  }
  return { lineIndex, wordIndex };
}

const KANA_MAP: Record<string, string> = {
  あ: 'a', い: 'i', う: 'u', え: 'e', お: 'o',
  か: 'ka', き: 'ki', く: 'ku', け: 'ke', こ: 'ko',
  さ: 'sa', し: 'shi', す: 'su', せ: 'se', そ: 'so',
  た: 'ta', ち: 'chi', つ: 'tsu', て: 'te', と: 'to',
  な: 'na', に: 'ni', ぬ: 'nu', ね: 'ne', の: 'no',
  は: 'ha', ひ: 'hi', ふ: 'fu', へ: 'he', ほ: 'ho',
  ま: 'ma', み: 'mi', む: 'mu', め: 'me', も: 'mo',
  や: 'ya', ゆ: 'yu', よ: 'yo',
  ら: 'ra', り: 'ri', る: 'ru', れ: 're', ろ: 'ro',
  わ: 'wa', を: 'wo', ん: 'n',
  が: 'ga', ぎ: 'gi', ぐ: 'gu', げ: 'ge', ご: 'go',
  ざ: 'za', じ: 'ji', ず: 'zu', ぜ: 'ze', ぞ: 'zo',
  だ: 'da', ぢ: 'ji', づ: 'zu', で: 'de', ど: 'do',
  ば: 'ba', び: 'bi', ぶ: 'bu', べ: 'be', ぼ: 'bo',
  ぱ: 'pa', ぴ: 'pi', ぷ: 'pu', ぺ: 'pe', ぽ: 'po',
  ー: '-',
};

export function kanaToRomaji(input: string): string {
  return Array.from(input)
    .map((ch) => KANA_MAP[ch] ?? ch)
    .join('');
}

export function parseCueTimestampMs(mmSsFf: string): number {
  const parts = mmSsFf.trim().split(':');
  if (parts.length !== 3) return 0;
  const mins = Number.parseInt(parts[0], 10) || 0;
  const secs = Number.parseInt(parts[1], 10) || 0;
  const frames = Number.parseInt(parts[2], 10) || 0;
  return mins * 60000 + secs * 1000 + Math.floor((frames * 1000) / 75);
}

export function formatCueTimestampMs(ms: number): string {
  const totalFrames = Math.floor((ms * 75 + 500) / 1000);
  const frames = totalFrames % 75;
  const totalSecs = Math.floor(totalFrames / 75);
  const secs = totalSecs % 60;
  const mins = Math.floor(totalSecs / 60);
  const pad = (n: number) => String(n).padStart(2, '0');
  return `${pad(mins)}:${pad(secs)}:${pad(frames)}`;
}

export function parseCueSheet(cueText: string, containerDurationMs = 0): CueSheet {
  const sheet: CueSheet = {
    albumTitle: '',
    albumPerformer: '',
    genre: '',
    date: '',
    catalog: '',
    tracks: [],
  };

  let currentFile = '';
  let activeTrack: CueTrackEntry | null = null;
  const unquote = (s: string) => s.trim().replace(/^"(.*)"$/, '$1');

  for (const raw of cueText.split(/\r?\n/)) {
    const line = raw.trim();
    if (!line) continue;
    const upper = line.toUpperCase();
    if (upper.startsWith('REM GENRE ')) sheet.genre = unquote(line.slice(10));
    else if (upper.startsWith('REM DATE ')) sheet.date = unquote(line.slice(9));
    else if (upper.startsWith('CATALOG ')) sheet.catalog = unquote(line.slice(8));
    else if (upper.startsWith('FILE ')) {
      const m = line.match(/^FILE\s+"([^"]+)"/i);
      currentFile = m ? m[1] : line.slice(5).trim();
    } else if (upper.startsWith('TRACK ')) {
      const num = Number.parseInt(line.slice(6).trim().split(/\s+/)[0], 10) || sheet.tracks.length + 1;
      const entry: CueTrackEntry = {
        trackNumber: num,
        title: '',
        performer: '',
        isrc: '',
        fileRef: currentFile,
        index00Ms: 0,
        hasIndex00: false,
        index01Ms: 0,
        endMs: 0,
      };
      sheet.tracks.push(entry);
      activeTrack = entry;
    } else if (upper.startsWith('TITLE ')) {
      const val = unquote(line.slice(6));
      if (activeTrack) activeTrack.title = val;
      else sheet.albumTitle = val;
    } else if (upper.startsWith('PERFORMER ')) {
      const val = unquote(line.slice(10));
      if (activeTrack) activeTrack.performer = val;
      else sheet.albumPerformer = val;
    } else if (upper.startsWith('ISRC ')) {
      if (activeTrack) activeTrack.isrc = unquote(line.slice(5));
    } else if (upper.startsWith('INDEX 00 ')) {
      if (activeTrack) {
        activeTrack.index00Ms = parseCueTimestampMs(line.slice(9));
        activeTrack.hasIndex00 = true;
      }
    } else if (upper.startsWith('INDEX 01 ')) {
      if (activeTrack) {
        activeTrack.index01Ms = parseCueTimestampMs(line.slice(9));
      }
    }
  }

  for (let i = 0; i < sheet.tracks.length; i++) {
    if (!sheet.tracks[i].performer) sheet.tracks[i].performer = sheet.albumPerformer;
    if (i + 1 < sheet.tracks.length && sheet.tracks[i].fileRef === sheet.tracks[i + 1].fileRef) {
      sheet.tracks[i].endMs = sheet.tracks[i + 1].hasIndex00
        ? sheet.tracks[i + 1].index00Ms
        : sheet.tracks[i + 1].index01Ms;
    } else if (containerDurationMs > 0 && sheet.tracks[i].index01Ms < containerDurationMs) {
      sheet.tracks[i].endMs = containerDurationMs;
    }
  }

  return sheet;
}
