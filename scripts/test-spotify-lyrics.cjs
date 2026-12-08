const assert = require('node:assert/strict');
const test = require('node:test');
const { spotifyLyrics } = require('../MusicBridge/client/spotify-lyrics.cjs');

const track = {
    title: 'Song & Moon',
    artists: ['A Band', 'Guest Name'],
    album: 'Record 1',
    durationMs: 187250,
};
const exact = {
    trackName: track.title,
    artistName: 'A Band feat. Guest Name',
    albumName: track.album,
    duration: 187,
    syncedLyrics: '[offset:300]\n[00:01.25] first line\n[00:20.45] second line',
};

function response(records) {
    return new Response(JSON.stringify(records));
}

test('LRCLIB matches title, artists, album and duration before normalizing LRC', async () => {
    const result = await spotifyLyrics(track, async (url, options) => {
        assert.equal(url.origin, 'https://lrclib.net');
        assert.equal(url.pathname, '/api/search');
        assert.equal(url.searchParams.get('track_name'), track.title);
        assert.equal(url.searchParams.get('artist_name'), track.artists[0]);
        assert.match(options.headers['User-Agent'], /^Rhine Music Database/);
        return response([
            { ...exact, albumName: 'Compilation', syncedLyrics: '[00:02] alternate\n[00:03] line' },
            { ...exact, duration: 204 },
            { ...exact, artistName: 'Another Band' },
            { ...exact, trackName: 'Song & Moon (Live)' },
            exact,
        ]);
    });

    assert.equal(result.code, 200);
    assert.equal(result.value.source, 'lrclib');
    assert.equal(result.value.timing, 'line');
    assert.equal(result.value.offsetMs, 300);
    assert.deepEqual(
        result.value.lines.map((line) => [line.startMs, line.text]),
        [
            [1250, 'first line'],
            [20450, 'second line'],
        ],
    );
});

test('LRCLIB rejects other recordings and preserves plain and instrumental results', async () => {
    const missing = await spotifyLyrics(track, async () =>
        response([
            { ...exact, duration: 180 },
            { ...exact, artistName: 'Other Band' },
        ]),
    );
    assert.deepEqual(missing, { code: 200, value: null });

    const plain = await spotifyLyrics(track, async () =>
        response([{ ...exact, syncedLyrics: null, plainLyrics: '[Spoken intro]\nexample text' }]),
    );
    assert.equal(plain.value.timing, 'none');
    assert.equal(plain.value.plainText, '[Spoken intro]\nexample text');

    const instrumental = await spotifyLyrics(track, async () =>
        response([{ ...exact, syncedLyrics: null, instrumental: true }]),
    );
    assert.equal(instrumental.value.instrumental, true);
    assert.deepEqual(instrumental.value.lines, []);
});

test('LRCLIB errors remain recoverable and rate limiting honors Retry-After', async () => {
    assert.deepEqual(await spotifyLyrics(track, async () => new Response('offline', { status: 503 })), {
        code: 502,
    });
    assert.deepEqual(
        await spotifyLyrics(
            track,
            async () => new Response('', { status: 429, headers: { 'Retry-After': '60' } }),
        ),
        { code: 429 },
    );
    let called = false;
    const blocked = await spotifyLyrics(track, async () => {
        called = true;
        return response([]);
    });
    assert.deepEqual(blocked, { code: 429 });
    assert.equal(called, false);
});
