const { normalizeLyrics } = require('../lyrics-format.cjs');

const AGENT = 'Rhine Music Database (https://github.com/Rhine-Music-Database/Rhine-Music-Database)';
const MAX_RESPONSE_BYTES = 1024 * 1024;
const MAX_FIELD_LENGTH = 500;
let retryAfter = 0;

function key(text = '') {
    return text
        .normalize('NFKC')
        .toLowerCase()
        .replace(/[^\p{L}\p{M}\p{N}]+/gu, '');
}

function artistKey(text) {
    return key(text.replace(/\b(feat(?:uring)?|ft|and)\b/gi, ' '));
}

function sameArtist(name, artists, sameAlbum) {
    if (typeof name !== 'string') {
        return false;
    }
    const candidate = artistKey(name);
    return (
        candidate &&
        (candidate === artistKey(artists.join(' ')) || (sameAlbum && candidate === artistKey(artists[0])))
    );
}

function selectRecord(records, track) {
    const title = key(track.title);
    const album = key(track.album);
    let best;
    let highest = -Infinity;
    for (const record of records) {
        if (
            !record ||
            typeof record.trackName !== 'string' ||
            key(record.trackName) !== title ||
            !Number.isFinite(record.duration) ||
            record.duration <= 0
        ) {
            continue;
        }
        const durationDifference = Math.abs(record.duration - track.duration);
        const sameAlbum = album && typeof record.albumName === 'string' && key(record.albumName) === album;
        if (durationDifference > 2 || !sameArtist(record.artistName, track.artists, sameAlbum)) {
            continue;
        }
        const hasTimed = typeof record.syncedLyrics === 'string' && record.syncedLyrics.trim();
        const hasPlain = typeof record.plainLyrics === 'string' && record.plainLyrics.trim();
        if (record.instrumental !== true && !hasTimed && !hasPlain) {
            continue;
        }
        const score = (sameAlbum ? 10 : 0) + (hasTimed ? 5 : hasPlain ? 3 : 0) - durationDifference;
        if (score > highest) {
            best = record;
            highest = score;
        }
    }
    return best;
}

async function readRecords(response) {
    const reader = response.body?.getReader();
    if (!reader) {
        throw new Error('LRCLIB returned an empty response');
    }
    const chunks = [];
    let size = 0;
    for (;;) {
        const { value, done } = await reader.read();
        if (done) {
            break;
        }
        size += value.length;
        if (size > MAX_RESPONSE_BYTES) {
            await reader.cancel();
            throw new Error('LRCLIB response too large');
        }
        chunks.push(value);
    }
    const records = JSON.parse(Buffer.concat(chunks).toString('utf8'));
    if (!Array.isArray(records)) {
        throw new Error('Unexpected LRCLIB response');
    }
    return records;
}

async function spotifyLyrics(track, request = fetch) {
    const { title, album, artists, durationMs } = track ?? {};
    if (
        typeof title !== 'string' ||
        !title.trim() ||
        title.length > MAX_FIELD_LENGTH ||
        typeof album !== 'string' ||
        album.length > MAX_FIELD_LENGTH ||
        !Array.isArray(artists) ||
        artists.length === 0 ||
        artists.length > 30 ||
        artists.some((name) => typeof name !== 'string' || !name.trim() || name.length > MAX_FIELD_LENGTH) ||
        !Number.isFinite(durationMs) ||
        durationMs <= 0
    ) {
        return { code: 400 };
    }
    if (Date.now() < retryAfter) {
        return { code: 429 };
    }

    try {
        const url = new URL('https://lrclib.net/api/search');
        url.searchParams.set('track_name', title);
        url.searchParams.set('artist_name', artists[0]);
        const response = await request(url, {
            headers: { 'User-Agent': AGENT, Accept: 'application/json' },
            redirect: 'error',
            signal: AbortSignal.timeout(8000),
        });
        if (response.status === 429) {
            const header = response.headers.get('retry-after');
            const seconds = Number(header);
            const delay =
                header === null
                    ? 60000
                    : Number.isFinite(seconds)
                      ? seconds * 1000
                      : Date.parse(header) - Date.now();
            retryAfter = Date.now() + (Number.isFinite(delay) ? Math.max(1000, delay) : 60000);
            await response.body?.cancel();
            return { code: 429 };
        }
        if (!response.ok) {
            await response.body?.cancel();
            return { code: 502 };
        }

        const record = selectRecord(await readRecords(response), {
            title,
            album,
            artists,
            duration: durationMs / 1000,
        });
        if (!record) {
            return { code: 200, value: null };
        }
        const { document } = normalizeLyrics(
            'lrclib',
            { lrc: record.syncedLyrics },
            { title, artist: artists[0] },
        );
        if (document.timing === 'none' && typeof record.plainLyrics === 'string') {
            document.plainText = record.plainLyrics.slice(0, MAX_RESPONSE_BYTES).trim() || document.plainText;
        }
        return { code: 200, value: { ...document, instrumental: record.instrumental === true } };
    } catch {
        return { code: 502 };
    }
}

module.exports = { spotifyLyrics };
