# `src/yandex` — Yandex Music HTTP client

Talks to the unofficial Yandex Music API (`https://api.music.yandex.net`) and to Yandex OAuth
(`https://oauth.yandex.ru`): sends authorised JSON and form requests, parses the account, tracks,
playlists, albums, artists, stations, waves and search results, reports plays and wave feedback,
turns a track id into the link of its file (a signed mp3 link, or an AAC in MP4 file at the
economy quality), downloads that file as its bytes arrive, runs the OAuth device-code login, and
finds, normalises and stores the token. The endpoints are the ones Yaamp used. Every network call
is asynchronous and answers through a callback or a signal. The module does not play audio, fetch
cover images or decide what plays next: that is [src/core](../core/README.md) (`Player`,
`CoverCache`). It shows nothing on screen: the login dialog and the library menu are in
[src/ui](../ui/README.md), and where the token file lives is decided in
[src/app](../app/README.md). Namespace `Yandex`, library `qiyaa_yandex`.

| File | Contains |
|---|---|
| `api_client.h/.cpp` | `ApiClient` — authorised GET/POST, the `{"result": …}` envelope, the pending-POST count; `Account`, `Track`, `ResolvedUrl`, `RequestError`, `ClassifyReply`, `TForm`; `accountStatus`, `tracks`, `resolveTrackUrl`, `lyricsText`, `reportPlayStarted` |
| `download.h/.cpp` | `Download` — a track file's bytes as they arrive, made by `ApiClient::download` |
| `file_info.h/.cpp` | `Quality`, `QualityKey`, `QualityFromKey`; `FileInfoRequest`, `FileInfo`, `SignFileInfo`, `FileInfoQuery`, `ParseFileInfo`, `IsUsable`, `kFileInfoClient` — `GET /get-file-info`, the economy file |
| `library.h/.cpp` | `Library` — the logged-in account, likes and dislikes, playlists, "For you" playlists, artists, albums, stations, waves (rotor sessions, feedback, the wheel), search; `NamedReference`, `PlaylistReference`, `Station`, `WaveBatch`, `Wave`, `WaveEvent`, `SearchResult` |
| `oauth.h/.cpp` | `DeviceLogin` — the OAuth device-code flow; `BrowserLoginUrl` for the implicit-grant fallback |
| `token.h/.cpp` | `NormalizeToken`, `FindToken`, `SaveToken`, `ForgetToken`; `TokenSource` |
| `track_url.h/.cpp` | `ParseDownloadVariants`, `PickBestVariant`, `ParseDownloadInfo`, `BuildTrackUrl` — from download-info to a signed mp3 link; `DownloadVariant`, `DownloadInfo` |

## Dependencies

- `qiyaa_yandex` links PUBLIC `Qt6::Core` and `Qt6::Network`, nothing PRIVATE.
- It deliberately links no other project module and neither `Qt6::Gui` nor `Qt6::Widgets`. It sits
  at the bottom of the module order; which modules link it is in
  [docs/architecture.md](../../docs/architecture.md#modules).
- Inside the module: `library.h` and `download.h` include `api_client.h`, `api_client.h` includes
  `file_info.h`, and `api_client.cpp` includes `download.h` and `track_url.h`. `oauth` and `token`
  include only their own headers.

```bash
grep -rn --include='*.cpp' --include='*.h' '#include "' src/yandex/ | grep -v '"yandex/'   # must print nothing
grep -rnw --include='*.cpp' --include='*.h' 'throw' src/yandex/                           # must print nothing
```

## `api_client.h` — `ApiClient`

```cpp
struct Account {
    QString uid;
    QString login;
    QString displayName;   // login when the account has no display name
};

struct Track {
    QString id;            // decimal id as text
    QString albumId;       // first album; empty when the track has none
    QString title;         // " (version)" appended when the track has a version
    QStringList artists;
    qint64 durationMs = 0;
    bool available = true;
    QString albumTitle;
    int year = 0;
    QString genre;
    QString coverUri;      // "avatars.yandex.net/get-music-content/.../%%", %% = size

    QUrl webUrl() const;                   // the track's music.yandex.ru page
    QUrl coverUrl(int size = 400) const;   // empty when coverUri is empty
};

struct ResolvedUrl {
    QUrl url;
    int bitrateKbps = 0;
    QString codec;         // "mp3", "he-aac-mp4"…
};

struct RequestError {
    enum class Kind { None, Network, Http, Content };
    Kind kind = Kind::None;
    int httpStatus = 0;   // the server's status, when it answered
    QString text;         // the same text the QString callbacks get
    bool isError() const;
};
RequestError ClassifyReply(const QNetworkReply& reply);   // text left empty

using TForm = QList<std::pair<QString, QString>>;

class ApiClient : public QObject {
public:
    template <typename T>
    using TCallback = std::function<void(const T& value, const QString& error)>;
    using TJsonCallback = std::function<void(const QJsonValue& result, const QString& error)>;
    using TClassifiedJsonCallback = std::function<void(const QJsonValue& result, const RequestError& error)>;

    explicit ApiClient(QNetworkAccessManager* networkAccessManager, QObject* parent = nullptr);

    void setToken(const QString& token);
    const QString& token() const;
    bool hasToken() const;
    QNetworkAccessManager* network() const;
    void setBaseUrl(const QString& base);   // tests: the mock server

    void getJson(const QString& path, const QUrlQuery& query, TJsonCallback callback);
    void getClassifiedJson(const QString& path, const QUrlQuery& query, TClassifiedJsonCallback callback);
    void postForm(const QString& path, const TForm& form, TJsonCallback callback);
    void postJson(const QString& path, const QJsonObject& body, TJsonCallback callback);

    void accountStatus(TCallback<Account> callback);
    void tracks(const QStringList& ids, TCallback<QList<Track>> callback);
    using TUrlCallback = std::function<void(const ResolvedUrl& link, const RequestError& error)>;
    void resolveTrackUrl(const QString& trackId, Quality quality, TUrlCallback callback);
    using TLyricsTextCallback = std::function<void(const std::optional<QString>& text, const RequestError& error)>;
    void lyricsText(const QString& trackId, TLyricsTextCallback callback);
    void reportPlayStarted(const Account& account, const QString& trackId, qint64 durationMs, const QString& playId);
    std::unique_ptr<Download> download(const QUrl& url);   // see download.h

    int pendingPosts() const;   // POSTs whose reply has not finished

    static Track ParseTrack(const QJsonValue& value);
    static std::optional<QString> ParseSupplementLyrics(const QJsonValue& result);
    static QString IdString(const QJsonValue& value);   // JSON number or string -> text

Q_SIGNALS:
    void postsSettled();   // pendingPosts() dropped to 0
    void requestFailed(Yandex::RequestError::Kind kind, int httpStatus);  // a JSON request (lyricsText too), download-info or get-file-info
};
```

- The client does not own `networkAccessManager`; the manager must outlive it. Use both from the
  thread that owns the manager (the GUI thread in the application).
- Every callback runs from the event loop on the client's thread, after the call that started the
  request has returned. It runs once per request: `callback(result, "")` on success, where
  `result` is the unwrapped envelope, and `callback({}, error)` on failure; typed calls pass a
  default-constructed value with the error. If the client is destroyed before the reply, the
  callback is dropped (the connection uses the client as its context).
- `path` is appended to the base URL (default `https://api.music.yandex.net`) as is. Headers,
  timeouts, body encodings and the envelope are in [API requests](#api-requests-and-the-envelope).
- `ParseTrack` reads the fields listed under [Track objects](#track-objects). `IdString` turns a
  JSON number into integer text (through `static_cast<qint64>`), returns a string as is, and
  anything else as an empty string.
- `Track::coverUrl(size)` replaces `%%` with `<size>x<size>` and prepends `https://` unless the URI
  already starts with `http`. `webUrl()` is `https://music.yandex.ru/album/<albumId>/track/<id>`, or
  `https://music.yandex.ru/track/<id>` without an album.
- `tracks(ids)` sends every id in one request; `Library::tracksByIds` does the chunking.
- `resolveTrackUrl(trackId, quality)` uses the part of `trackId` before the first `:` (so
  `id:albumId` is accepted). At `Quality::Standard` it makes two GETs, described in
  [Download info](#download-info-and-the-signed-link); the result is the signed link and the
  chosen variant's bitrate and codec. At `Quality::Economy` it first asks `GET /get-file-info`
  ([below](#get-file-info-the-economy-file)): a usable reply gives the file's link, `bitrate` and
  `codec`; a network failure is the callback's error, as for any link (spec QUAL-04); any other
  failure takes the standard path for the same track, with no error (QUAL-03), after
  `requestFailed` (so telemetry counts it: a revoked key shows up there) and a `qInfo` line.
- `lyricsText(trackId)` asks `GET /tracks/<id>/supplement` with the part of `trackId` before the
  first `:` (spec LYR-02). Its callback gets the text, or `nullopt` when the track has none: the
  reply then has no `lyrics`, an empty `fullLyrics` or `hasRights: false`
  (`ParseSupplementLyrics`). "No text" is a 200, so it is never an error and never
  `requestFailed`. An HTTP error or a broken connection is one, with `requestFailed`, like every
  `getClassifiedJson`.
- `reportPlayStarted` posts `/play-audio` and reports a start only: the played and end positions are
  always 0. `trackId` is `<id>` or `<id>:<albumId>`, the form `resolveTrackUrl` takes: the part
  before the first `:` is `track-id`, the rest `album-id` (empty without one). It has no callback; a
  failure is logged with `qWarning` (`play-audio failed: …`).
- `pendingPosts()` counts `postForm` and `postJson` requests; GETs, including both requests of
  `resolveTrackUrl`, are not counted. A POST is uncounted only after its callback has run, so a
  POST sent from inside a callback is counted before the total can reach 0. `postsSettled()` fires
  every time the count drops to 0. The application waits for it when quitting
  ([src/app](../app/README.md)).

**Traps:**
- The order of connections in `postForm` and `postJson` is load-bearing: `handleJson` connects
  first, `trackPost` second, so the count drops after the callback. Swapping the two calls makes
  `postsSettled` fire before a wave-feedback fallback is sent (test
  `postsSettleOnlyAfterTheFallback`).
- The error text is parsed downstream: `Library::waveFeedback` falls back only on errors that
  start with `HTTP 4`. Keep the format `HTTP <status> from <path>: <message>`.
- A 2xx reply whose top level is a JSON array or scalar is reported as an error. A 2xx object that
  happens to have a `result` member is unwrapped even if it is not an envelope.
- `IdString` goes through `double`: an id above 2^53 loses digits.
- `setToken` does not touch requests already in flight; they finish with the old token.
- `accountStatus` treats a reply without `account.uid` as an error even when the status is 200.
- `resolveTrackUrl` sends the `Authorization` header to whatever host `downloadInfoUrl` names.
- `resolveTrackUrl` can end up with a preview or a non-mp3 variant (see `PickBestVariant`).
- At `Quality::Economy`, a 401 or 403 of `get-file-info` is not an account failure: it falls back,
  and only the standard path's own answers can reach ERR-08.

## `download.h` — `Download`

```cpp
class Download : public QObject {
public:
    explicit Download(QNetworkReply* reply);   // takes the reply over
    ~Download() override;                      // aborts a running reply; no signal follows

Q_SIGNALS:
    void received(const QByteArray& bytes);               // the next bytes of the file, in order
    void finished(const Yandex::RequestError& error);     // once, after the last received
};
```

- `ApiClient::download(url)` sends `GET url` at once through the client's network manager. It
  sends neither `Authorization` nor `Accept-Language`: a signed link needs no token. Redirects use
  `NoLessSafeRedirectPolicy`, and the transfer is aborted after 30 s without data
  (`kDownloadTimeoutMs`).
- `received` carries the body as it arrives, from the event loop. The body of an error page (status
  400 or more) is never passed on.
- `finished` comes once and last. Its error is `ClassifyReply`'s with Qt's error text: a connection
  cut short is Network even after a status line and some bytes; a status of 400 or more is Http.
- There is no byte limit: the caller keeps or passes on what it receives.
- Tests: `aDownloadDeliversTheBytesInOrderAndFinishesOnce`, `aDownloadCutShortIsANetworkFailure`,
  `anErrorPageIsNotAudio`, `aDownloadSendsNoToken`, `deletingADownloadAbortsItWithoutSignals`.

**Traps:**
- `QNetworkReply::abort()` emits `finished` synchronously. The destructor disconnects the reply
  before it aborts it; otherwise a `Download` being deleted would still emit `finished`, mid-way
  through its own destruction (`deletingADownloadAbortsItWithoutSignals` fails without it).

## `library.h` — `Library`

```cpp
struct NamedReference { QString id; QString name; };

struct PlaylistReference {
    QString ownerUid;
    QString kind;
    QString title;
    int trackCount = 0;
};

struct Station {
    QString id;     // "type:tag", e.g. "genre:rock", "user:onyourwave"
    QString type;   // "genre", "mood", ...
    QString name;
};

struct WaveBatch {
    QString sessionId;
    QString batchId;
    QList<Track> tracks;
};

struct Wave {       // an entry of the wheel of waves: a preset with seeds
    QString name;
    QString description;
    QStringList seeds;
};

enum class WaveEvent { RadioStarted, TrackStarted, TrackFinished, Skip };

struct AlbumReference { QString id, title; QStringList artists; int year = 0; bool single = false; };
struct SearchResult {
    enum class Kind { None, Artist, Album, Track, Playlist, Other };
    Kind bestKind = Kind::None;  // the "type" of "best": None when absent, Other when unknown
    QString bestId;
    QString bestName;
    std::optional<Track> bestTrack;      // best.result when the type is track
    QList<Track> tracks;
    QList<NamedReference> artists;       // artists.results
    QList<AlbumReference> albums;        // albums.results: metaType music, available not false
};

class Library : public QObject {
public:
    template <typename T>
    using TCallback = ApiClient::TCallback<T>;

    explicit Library(ApiClient* api, QObject* parent = nullptr);
    ApiClient* api() const;

    void connectAccount(TCallback<Account> callback, std::function<bool()> isCurrent = {});
    void logout();
    bool isLoggedIn() const;
    const Account& account() const;

    void likedTracks(TCallback<QList<Track>> callback);
    void tracksByIds(const QStringList& ids, TCallback<QList<Track>> callback);
    void userPlaylists(TCallback<QList<PlaylistReference>> callback);
    void playlistTracks(const PlaylistReference& playlist, TCallback<QList<Track>> callback);
    void likedArtists(TCallback<QList<NamedReference>> callback);
    void artistTopTracks(const QString& artistId, TCallback<QList<Track>> callback);
    void likedAlbums(TCallback<QList<NamedReference>> callback);
    void albumTracks(const QString& albumId, TCallback<QList<Track>> callback);
    void stations(TCallback<QList<Station>> callback);
    void startWave(const QStringList& seeds, TCallback<WaveBatch> callback);
    void moreWave(const QString& sessionId, const QStringList& queue, TCallback<WaveBatch> callback);
    void search(const QString& text, TCallback<SearchResult> callback);
    void searchTracks(const QString& text,
                      std::function<void(const QList<Track>& tracks, const RequestError& error)> callback);

    void personalPlaylists(TCallback<QList<PlaylistReference>> callback);   // "For you"
    void playlistRecommendations(const PlaylistReference& playlist, TCallback<QList<Track>> callback);
    void wheelWaves(const QStringList& seeds, TCallback<QList<Wave>> callback);

    void waveFeedback(
        const QString& sessionId,
        const QString& stationId,
        const QString& batchId,
        WaveEvent event,
        const Track* track = nullptr,
        double playedSeconds = 0
    );
    static QString WaveEventName(WaveEvent event);

    bool isLiked(const QString& trackId) const;
    void setLiked(const QString& trackId, bool liked, TCallback<bool> callback);
    void dislike(const QString& trackId, TCallback<bool> callback);

    static QList<Track> ParseTrackArray(const QJsonArray& items);
    static WaveBatch ParseWaveBatch(const QJsonValue& result);

Q_SIGNALS:
    void accountChanged();
    void likesChanged();
};
```

- The library does not own `api`; the client must outlive it. Threads and callback timing are the
  client's (see above), with the one exception in the traps.
- `likedTracks`, `userPlaylists`, `likedArtists`, `likedAlbums`, `setLiked` and `dislike` use
  `/users/<account().uid>/…`. Every request and reply shape is in the
  [endpoint table](#endpoints-of-apimusicyandexnet).
- `connectAccount` asks `accountStatus`. On success it stores the account and emits
  `accountChanged` before the callback runs.
- `logout` clears the account and the liked set, sets the client's token to empty, and emits
  `accountChanged`, then `likesChanged`. It does not touch the token file; the application calls
  `ForgetToken` for that.
- The liked set behind `isLiked` is replaced by `likedTracks` (with `likesChanged` emitted as soon
  as the ids arrive, before the track metadata), and updated by `setLiked` and `dislike` when the
  server accepts them; `dislike` emits `likesChanged` only if the track was liked. `isLiked` is
  false for every id until `likedTracks` has answered.
- `tracksByIds` asks for 250 ids per request (`kTracksPerRequest`), one request after another,
  and concatenates the replies in request order; within a request the order is the server's, and
  ids it does not return are missing. After an error the callback gets the tracks of the requests
  that succeeded, together with the error.
- `playlistTracks` and `playlistRecommendations` use the track objects embedded in the items when
  every one of them has a title, and otherwise fetch all ids through `tracksByIds`.
- `artistTopTracks` fetches the first 100 ids by rating (`kArtistTopLimit`).
- `likedAlbums` resolves the liked ids with one `POST /albums`, drops podcasts and names each
  album `First artist - Title` (the title alone without artists).
- `albumTracks` joins all volumes (discs) in order; a track without an album id gets the
  requested one.
- `startWave` opens a rotor session and fails when the reply has no `radioSessionId`. `moreWave`
  asks the session for the next batch, given the ids of the queued tracks; when the reply has no
  session id, the batch keeps the one passed in.
- `personalPlaylists` returns the "For you" playlists (Плейлист дня, Дежавю, Премьера,
  Тайник, …). `wheelWaves` returns waves suggested around `seeds`, for example the wave that is
  playing.
- `waveFeedback` tells the wave what the user did, so that "My Vibe" adapts. It is
  fire-and-forget: no callback, failures are logged. It builds one
  [event object](#wave-feedback-event) and sends it:
  1. to the station endpoint when `sessionId` is empty or the session is already marked;
  2. otherwise to the session endpoint. If that fails with an error starting with `HTTP 4`, it
     logs with `qInfo`, marks the session and re-sends the event to the station endpoint. Any
     other error (a 5xx, or status 0 for a timeout) is logged with `qWarning` and not re-sent,
     because the server may have counted the event; a second copy would count twice.

  The station endpoint is skipped when `stationId` is empty.
- `setLiked` and `dislike` call back with `true, ""` on success and `false, error` otherwise.
- If the library is destroyed before a reply, callbacks that need the library afterwards are
  dropped: `connectAccount`, `tracksByIds` and everything that ends in it (`likedTracks`,
  `playlistTracks`, `playlistRecommendations`, `artistTopTracks`), `likedAlbums`, `setLiked`,
  `dislike` and the feedback fallback. The others still call back while the client lives.

**Traps:**
- `tracksByIds({})` calls back synchronously, before it returns.
- A user-scoped call before `connectAccount` has succeeded requests `/users//…` and fails.
- A failed `connectAccount` keeps the previous account in the library. The account controller
  clears the rejected session. Logout or a newer `connectAccount` supersedes an outstanding
  profile request. The optional validity check lets the account controller invalidate a request
  before its replacement is dispatched. Invalid replies are discarded before publishing the
  profile or calling back.
- Embedded tracks are all or nothing: one item without a title makes the library fetch every id
  again, and an item shaped `{"track": {…}}` without a top-level `id` adds an empty id to that
  request.
- `likedAlbums` puts every album id into one form; unlike tracks, albums are not chunked.
- The feedback fallback depends on the error text of `ApiClient` (`HTTP 4…`). A session marked for
  the station endpoint stays marked for the life of the `Library`, logout included; the set only
  grows.
- `sessionId` and `stationId` go into the path unencoded (`user:onyourwave` keeps its colon); only
  `batch-id` is percent-encoded.
- The session endpoint wants `{"event": …, "batchId": …}`, the station endpoint the bare event.
  Do not unify the bodies.

## `oauth.h` — `DeviceLogin`

```cpp
class DeviceLogin : public QObject {
public:
    explicit DeviceLogin(QNetworkAccessManager* networkAccessManager, QObject* parent = nullptr);
    ~DeviceLogin() override;   // cancels

    void setBaseUrl(const QString& base);   // tests: instead of https://oauth.yandex.ru

    void start();
    void cancel();

    static QUrl BrowserLoginUrl();   // implicit-grant login page for the fallback

Q_SIGNALS:
    void codeReady(const QString& userCode, const QUrl& verificationUrl);
    void succeeded(const QString& token);
    void failed(const QString& error);
};
```

Two ways to a token without an embedded browser:
1. **Device flow** (`start`): the server hands out a short code, the user enters it at
   `ya.ru/device` in any browser, even on a phone, and `DeviceLogin` polls until the token is
   issued.
2. **Fallback** (`BrowserLoginUrl`): the login page opens in the system browser. After logging in,
   Yandex redirects to `music.yandex.ru/#access_token=…`; the user pastes that address, or the
   bare token, into the dialog ([src/ui](../ui/README.md)), which passes it through
   `NormalizeToken`.

- `start()` cancels a running flow, then asks for a device code. Each `start()` ends in exactly one
  of `succeeded` or `failed`, unless `cancel()` or the destructor comes first; `codeReady` fires
  at most once before that.
- Polling uses a single-shot timer with the server's `interval` (default 5 s, at least 1 s).
  `authorization_pending` polls again; `slow_down` adds 2 s to the interval, then polls again. The
  code lives `expires_in` seconds (default 300); the first poll after that emits
  `failed("the code has expired, start again")`.
- `cancel()` stops the timer, aborts the request in flight and forgets the device code. It emits
  nothing, and the aborted reply is ignored.
- Requests carry no `Authorization` header and have a 20 s transfer timeout. The client id and
  secret are those of Yandex Music's public OAuth client (the note next to them in `oauth.cpp`
  says whose).
- Only the access token is passed on; `expires_in` and any refresh token of the `/token` reply
  are ignored.
- Same threading and ownership rules as `ApiClient`: `networkAccessManager` is not owned and must
  outlive the object.

**Traps:**
- A transport error while polling (timeout, network down) ends the flow with `failed(<Qt error>)`;
  there is no retry.
- `BrowserLoginUrl` is static and always points at `https://oauth.yandex.ru`; `setBaseUrl` does
  not change it.
- The expiry text is Russian because the dialog shows it as is; the other failure texts come from
  the server or from Qt.
- The form encoding is a copy of `ApiClient::postForm`'s (`FormBody`). `DeviceLogin` does not use
  `ApiClient` because OAuth lives on another host and must not get the `OAuth` header.
- The HTTP status of `/device/code` is not checked: the reply counts as good when it has both
  `device_code` and `user_code`.

## `token.h` — token discovery and storage

```cpp
struct TokenSource {
    QString token;    // empty when none was found
    QString origin;   // "environment variable QIYAA_TOKEN" or the file path
};

QString NormalizeToken(const QByteArray& raw);   // empty when nothing token-like is found
TokenSource FindToken(const QString& tokenFile, const QStringList& importFiles);
bool SaveToken(const QString& tokenFile, const QString& token);   // false when not written
void ForgetToken(const QString& tokenFile);
```

- `FindToken` looks in this order and stops at the first hit:
  1. `$QIYAA_TOKEN`, if it normalises to a token; origin `environment variable QIYAA_TOKEN`.
  2. `tokenFile`, if it can be opened for reading: its token, or an empty `TokenSource` when the
     file is empty or holds no token. The import files are then not tried, because an empty own
     file means the user logged out.
  3. Each of `importFiles` in order; files that do not open or hold no token are skipped.
  4. Otherwise an empty `TokenSource`.

  The application passes its own `token` file and Yaamp's `token.json` files
  ([src/app](../app/README.md)).
- `SaveToken` creates or truncates the file, sets owner read/write (mode 0600) and writes the
  token as UTF-8 with no newline. It returns false when the file does not open or nothing was
  written, so an empty token gives false. The parent directory must exist.
- `ForgetToken` leaves an empty file with mode 0600, which also stops `FindToken` from importing
  the old Yaamp token again. Failures are silent.
- There is no keychain: the token sits in a plain file.

**Traps:**
- The application tells an imported token by its origin (not under its config directory and not
  starting with `environment`) and then saves it to its own file. Changing the origin texts
  breaks that.
- The mode is set after the file is opened, so a newly created file briefly has the default
  (umask) mode. On Windows Qt maps the mode to the read-only attribute only; the file keeps the
  permissions of its folder.
- Truncate-then-write is not atomic: a crash in between leaves an empty file, which `FindToken`
  reads as "logged out".

## `track_url.h` — download-info and link signing

```cpp
struct DownloadVariant {   // one entry of GET /tracks/{id}/download-info
    QString codec;
    int bitrateKbps = 0;
    bool preview = false;
    QUrl downloadInfoUrl;
};

struct DownloadInfo {      // reply of GET {downloadInfoUrl}&format=json
    QString host;
    QString path;
    QString ts;
    QString s;
};

QList<DownloadVariant> ParseDownloadVariants(const QJsonArray& result);
// nullopt when empty
std::optional<DownloadVariant> PickBestVariant(const QList<DownloadVariant>& variants);
std::optional<DownloadInfo> ParseDownloadInfo(const QByteArray& json);   // nullopt when unusable
QUrl BuildTrackUrl(const DownloadInfo& info);
```

- Pure functions: no network, no state, callable from any thread.
- `ParseDownloadVariants` drops entries whose `downloadInfoUrl` is missing or not a valid URL.
- `PickBestVariant` takes the highest `bitrateKbps` among the `mp3` variants that are not
  previews; on a tie the first wins. If none qualifies it returns the first variant whatever its
  codec or preview flag, and `nullopt` only for an empty list.
- `ParseDownloadInfo` and `BuildTrackUrl` follow
  [Download info and the signed link](#download-info-and-the-signed-link).

**Traps:**
- The fallback to the first variant can give the player a preview or an AAC stream, still under
  `/get-mp3/`.
- `ts` is not required; an empty one yields `…/get-mp3/<sign>//<path>`.
- Tests `signsTrackUrlLikeYaamp`, `downloadVariantsAreParsedAndTheBestIsPicked` and
  `storageReplyGivesTheSignedLink` in `tests/yandex_test.cpp` pin the signing and the choice.
  The last two read `spec/fixtures/yandex/tracks-download-info` and `storage-download-info`,
  whose expected links the Android tests check too.

## `file_info.h` — `get-file-info`, the economy file

```cpp
enum class Quality { Standard, Economy };
QString QualityKey(Quality quality);                         // "standard", "economy"
std::optional<Quality> QualityFromKey(const QString& key);   // nullopt for anything else

inline constexpr char kFileInfoClient[] = "YandexMusicDesktopAppWindows/5.95.0";

struct FileInfoRequest { QString trackId; QString quality; QStringList codecs; QString transport; };
struct FileInfo {
    QString quality;      // the level the server chose
    QString codec;
    int bitrateKbps = 0;
    QString transport;    // "raw" or "encraw"
    QUrl url;
    QStringList urls;     // mirrors of url
    QString key;          // hex AES key, encraw only
};

QString SignFileInfo(const FileInfoRequest& request, qint64 timestamp);   // Unix seconds
QString FileInfoQuery(const FileInfoRequest& request, qint64 timestamp);  // percent-encoded
std::optional<FileInfo> ParseFileInfo(const QJsonValue& result);          // nullopt without an https url
bool IsUsable(const FileInfo& info, const FileInfoRequest& request);
```

- Pure functions, like `track_url`.
- The economy request is `quality=lq`, `codecs=he-aac-mp4,mp3`, `transports=raw`, signed with
  the current time ([Get file info](#get-file-info-the-economy-file)).
- `ParseFileInfo` reads `result.downloadInfo`; `url` must be an `https` URL with a host.
- `IsUsable`: `transport` is `raw` and `codec` is one of the codecs asked for. An `encraw` reply
  (encrypted) or a codec not asked for falls back.

**Traps:**
- `FileInfoQuery` percent-encodes every value itself, and `ApiClient` sets it with
  `QUrl::StrictMode`. Building the query with `QUrlQuery` would leave the signature's `+` bare,
  the server would read a space and answer 403 `not-allowed` (test
  `signsFileInfoLikeTheSpecExample` pins the encoded URL).
- The key is the one of Yandex Music's Windows app and is checked together with
  `kFileInfoClient`. Yandex has revoked keys before (its Android app's); then every economy link
  falls back to the standard one, which is why the fallback exists.

## Formats read

### Token file

A text file, read up to 64 KiB (`64 * 1024` bytes); the rest is ignored. `NormalizeToken` also
handles `$QIYAA_TOKEN` and text pasted into the login dialog. After UTF-8 decoding and trimming
whitespace, it applies these steps in order:

1. If the text starts with `{` or `"`, it is parsed as JSON: a string is taken as the token, an
   object gives its `access_token`.
2. If the text contains `access_token=`, the token is what follows, up to `&`, `#` or whitespace
   (a redirect URL such as `https://music.yandex.ru/#access_token=y0_…&token_type=bearer`).
3. A leading `OAuth ` (any case) is removed.
4. What remains must match `^[A-Za-z0-9._\-]{10,}$`: tokens are URL-safe ASCII, and anything else
   means the parse found garbage.

Refused (empty result): an empty file, and anything that fails step 4. Files written by
`SaveToken` hold the bare token without a newline; an empty file means "logged out".

### API requests and the envelope

- Base URL `https://api.music.yandex.net`. Every request has `Accept-Language: ru` and, when the
  token is not empty, `Authorization: OAuth <token>`. Transfer timeout 20 000 ms (`kTimeoutMs`).
  Redirects are followed unless they are less safe (`NoLessSafeRedirectPolicy`: no https → http).
- Form bodies are `application/x-www-form-urlencoded`, keys and values percent-encoded and joined
  with `&`. JSON bodies are `application/json`, compact.
- A reply with a network error or status ≥ 400 is a failure (see [Errors](#errors)). Otherwise the
  body must be a JSON object. `{"result": X}` passes `X` on; an object without `result` is passed
  on whole. Most endpoints wrap the payload in `result`; newer ones, such as `/wheel/new`, do not.

### Endpoints of api.music.yandex.net

Replies are listed after unwrapping. `<uid>` is the logged-in account's uid.

| Call | Request | Reply fields read |
|---|---|---|
| `accountStatus` | `GET /account/status` | `account.uid` (required), `account.login`, `account.displayName` |
| `tracks`, `tracksByIds` | `POST /tracks/` form `track-ids=<id,id,…>`, `with-positions=false` | array of [track objects](#track-objects) |
| `resolveTrackUrl` | `GET /tracks/<id>/download-info`, then see [below](#download-info-and-the-signed-link) | array of `{codec, bitrateInKbps, preview, downloadInfoUrl}` |
| `resolveTrackUrl` at `Quality::Economy` | `GET /get-file-info` ([below](#get-file-info-the-economy-file)) | `{downloadInfo: {quality, codec, bitrate, transport, url, urls}}` |
| `lyricsText` | `GET /tracks/<id>/supplement` | `lyrics.fullLyrics` and `lyrics.hasRights` ([spec/player/lyrics.md](../../spec/player/lyrics.md#yandex-music)); `result` without `lyrics` when the track has no text |
| `reportPlayStarted` | `POST /play-audio` form `track-id`, `album-id` (both from `trackId`), `from=web-own_tracks-track-track-main`, `play-id`, `uid`, `timestamp` and `client-now` (both the current UTC time, ISO 8601 with ms), `track-length-seconds` (`durationMs / 1000.0`, may have a fraction), `total-played-seconds=0`, `end-position-seconds=0` | none |
| `likedTracks` | `GET /users/<uid>/likes/tracks` | `library.tracks[].id`, then `tracksByIds` |
| `userPlaylists` | `GET /users/<uid>/playlists/list` | array of playlists: `uid` (or `owner.uid`), `kind`, `title`, `trackCount`; entries without `kind` dropped |
| `playlistTracks` | `GET /users/<ownerUid>/playlists/<kind>` | `tracks[]` items |
| `playlistRecommendations` | `GET /users/<ownerUid>/playlists/<kind>/recommendations` | `tracks[]` items |
| `personalPlaylists` | `GET /landing3?blocks=personalplaylists` | `blocks[].entities[].data`: a "generated playlist" whose `data` member, when it is an object, is the playlist itself: `uid` (or `owner.uid`), `kind`, `title`, `trackCount`; entries without owner or `kind` dropped |
| `wheelWaves` | `POST /wheel/new` JSON `{"context": {"type": "WAVE", "data": {"seeds": [...]}}, "feedbacks": []}` | not wrapped: `items[]` with `type == "WAVE"` give `data.wave.{name, description, seeds[]}`; entries without name or seeds dropped |
| `waveFeedback` (session) | `POST /rotor/session/<sessionId>/feedback` JSON `{"event": <event>, "batchId": "<batchId>"}`, `batchId` left out when empty | none |
| `waveFeedback` (station) | `POST /rotor/station/<stationId>/feedback?batch-id=<batchId>` JSON `<event>`, query left out when `batchId` is empty | none |
| `likedArtists` | `GET /users/<uid>/likes/artists` | array of artist objects or `{"artist": {…}}`: `id`, `name`; entries without `id` dropped |
| `artistTopTracks` | `GET /artists/<id>/track-ids-by-rating` | `tracks[]` ids, the first 100 then `tracksByIds` |
| `likedAlbums` | `GET /users/<uid>/likes/albums`, then `POST /albums` form `album-ids=<id,id,…>` (skipped when there are no ids) | first: array of album objects or `{"album": {…}}`: `id`; second: array of `{id, title, type, artists[0].name}`, `type == "podcast"` dropped |
| `albumTracks` | `GET /albums/<id>/with-tracks` | `volumes[][]`, arrays of track objects |
| `stations` | `GET /rotor/stations/list?language=ru` | `[].station.{id.type, id.tag, name}`; entries without `id.type` dropped |
| `startWave` | `POST /rotor/session/new` JSON `{"seeds": [...], "includeTracksInResponse": true, "includeWaveModel": true, "interactive": true}` | `radioSessionId` (required), `batchId`, `sequence[]` |
| `moreWave` | `POST /rotor/session/<sessionId>/tracks` JSON `{"queue": ["<track id>", ...]}` | `radioSessionId` (optional), `batchId`, `sequence[]` |
| `search` | `GET /search?text=<text>&type=all&page=0` | `best.type`, `best.result.id`, `best.result.name` or else `best.result.title`, `best.result` as a track for a best track, `tracks.results[]`, `artists.results[]` (`id`, `name`), `albums.results[]` (`id`, `title`, the artists' names, `year`, `type` `single`) with `metaType` `music` and `available` not `false` |
| `searchTracks` | `GET /search?text=<text>&type=track&page=0` (the jam's search for guests, HOST-28) | `tracks.results[]`; the error by kind and HTTP status, so a 401 or 403 can be told apart |
| `setLiked` | `POST /users/<uid>/likes/tracks/add-multiple` (like) or `…/likes/tracks/remove` (unlike), form `track-ids=<id>` | none |
| `dislike` | `POST /users/<uid>/dislikes/tracks/add-multiple` form `track-ids=<id>` | none |

#### Track objects

`ParseTrack` reads `id` (number or string), `title`, `version` (appended as ` (version)`),
`artists[].name`, the first album `albums[0].{id, title, year, genre, coverUri}`, the track's own
`coverUri` and then `ogImage` when the album has no cover, `durationMs`, and `available` (true
when absent). `ParseTrackArray` parses an element from its `track` member when that member is an
object, as in `{"track": {…}}` or `{"id": …, "track": {…}}` (wave sequences, playlist items);
otherwise from the element itself.

#### Wave feedback event

| Field | Value | When |
|---|---|---|
| `type` | `radioStarted`, `trackStarted`, `trackFinished`, `skip` (`WaveEventName`) | always |
| `timestamp` | current UTC time, ISO 8601 with ms | always |
| `from` | `web-main-rup-radio-main` | `RadioStarted` |
| `trackId` | `<id>:<albumId>`, or `<id>` when the track has no album | a track is given |
| `totalPlayedSeconds` | `playedSeconds` rounded to 0.1 | `TrackFinished`, `Skip` |

### OAuth endpoints of oauth.yandex.ru

| Call | Request | Reply fields read |
|---|---|---|
| `start` | `POST /device/code` form `client_id`, `device_name=QiYaa (<host name>)` | `device_code` and `user_code` (both required), `verification_url` (`https://ya.ru/device` when missing or invalid), `interval` (s, default 5, at least 1), `expires_in` (s, default 300); on failure `error_description`, else `error` |
| poll | `POST /token` form `grant_type=device_code`, `code=<device_code>`, `client_id`, `client_secret` | `access_token`; otherwise `error` (`authorization_pending` and `slow_down` keep polling, anything else fails) and `error_description` |
| `BrowserLoginUrl` | `https://oauth.yandex.ru/authorize?response_type=token&client_id=<id>`, opened in the browser | — |

### Download info and the signed link

1. `GET /tracks/<id>/download-info` (enveloped) gives the variants; `PickBestVariant` chooses one.
2. `GET <downloadInfoUrl>` with `format=json` added to its query, with the same headers, not
   enveloped. The body must be a JSON object; `host`, `path`, `ts` and `s` are read as strings (a
   number is taken as integer text), other members such as `regional-host` are ignored. Refused
   (`nullopt`): not a JSON object, empty `host`, `path` not starting with `/`, empty `s`.
3. The link is

   ```
   https://{host}/get-mp3/{md5(salt + path[1:] + s)}/{ts}{path}
   ```

   The MD5 runs over the bytes of the salt `kSignSalt` (`track_url.cpp`), the UTF-8 path without its
   leading `/`, and the UTF-8 `s`, and is written as 32 lowercase hex digits. The path keeps its
   leading `/`, so it follows `ts` directly. Example from `signsTrackUrlLikeYaamp`: host
   `s123vla.storage.yandex.net`, path `/rmusic/U2FsdGVk/abc`, ts `000612a3b4c5d`, s `deadbeef` give
   `https://s123vla.storage.yandex.net/get-mp3/5c38e49c01f9a959428986790af6f9ca/000612a3b4c5d/rmusic/U2FsdGVk/abc`.

### Get file info: the economy file

```
GET /get-file-info?ts=<unix seconds>&trackId=<id>&quality=lq&codecs=he-aac-mp4%2Cmp3&transports=raw&sign=<sign>
X-Yandex-Music-Client: YandexMusicDesktopAppWindows/5.95.0
```

with the usual `Authorization` and `Accept-Language` headers. `sign` is base64 of
HMAC-SHA256(`kSignKey` of `file_info.cpp`, `ts + trackId + quality + codecs joined without commas
+ transport`) without its last character. Example from the spec: `ts` 1760000000, track
155647609 give `keefcyb+nfzl1cRn8glR+ZyzpQf/h2gSrMF0fHIOHpQ`. The reply is enveloped:
`result.downloadInfo` with `trackId, realId, quality, codec, bitrate, transport, gain, url,
urls[]` and `key` for `encraw`. For Yandex's economy level the file is HE-AAC 64 kbps in MP4
(`ftyp, uuid, moov, mdat`) on `strm*.strm.yandex.net`, which serves byte ranges; its link carries
its own expiry (`ts=<hex>` in the path, about 10 days). All of it, and what is known about
lossless, is in [spec/player/quality.md](../../spec/player/quality.md).

## Errors

The module throws nothing and catches nothing, and it has no `Error` class (the project's error
policy is in [docs/architecture.md](../../docs/architecture.md#errors)). Every failure is data:

| Where | Failure arrives as |
|---|---|
| `ApiClient`, `Library` calls | `callback(<empty value>, error)`; `tracksByIds` passes the tracks fetched so far; `setLiked` and `dislike` pass `false` |
| `reportPlayStarted`, `waveFeedback` | log lines only (`qWarning`, `qInfo` for the fallback) |
| `DeviceLogin` | the `failed(error)` signal |
| `Download` | `finished(error)` |
| `NormalizeToken`, `FindToken` | an empty `QString`, an empty `TokenSource` |
| `SaveToken`, `ForgetToken` | `false`; nothing |
| `track_url`, `file_info` functions | `std::nullopt`; `false` from `IsUsable` |

`resolveTrackUrl` reports a `RequestError`, so the `Player` can tell what to do without reading the
text (spec/player/errors.md). `ClassifyReply` decides the kind:

- **Network**: refused, closed by the remote side (also a body cut short after its status line),
  host not found, timeout, the transfer timeout (`OperationCanceledError` before Qt 6.11), a TLS
  handshake failure (captive portals), a temporary network failure and the proxy errors. These
  win over any status.
- **Http**: otherwise a status of 400 or more, in `httpStatus`.
- **Content**: any other failed reply, a reply that is not a JSON object, no usable download
  variant, a download-info reply without host, path and s.

The error strings, all in English except the device-code expiry:

| Text | Cause |
|---|---|
| `HTTP <status> from <path>: <message>` | network error or status ≥ 400. `<status>` is 0 when there was no HTTP reply (timeout, DNS, TLS, refused). `<message>` is the reply's `error.message`, else its `error` string, else Qt's error text. `<path>` is the URL path without the query. |
| `<path>: the <n>-byte reply is not a JSON object` | a 2xx reply that is not a JSON object |
| `not authorized (no uid) — token expired?` | `accountStatus`: no `account.uid` |
| `track <id>: none of <n> download variants has a usable link` | `resolveTrackUrl`: no variant with a valid `downloadInfoUrl` |
| `download-info: <Qt error>` | `resolveTrackUrl`: the second request failed |
| `download-info: no host, path and s in a <n>-byte reply` | `resolveTrackUrl`: `ParseDownloadInfo` refused the reply |
| `get-file-info: <Qt error>` | `resolveTrackUrl` at `Quality::Economy`: a network failure (other failures fall back and log `get-file-info for track <id>: HTTP <status>, <codec/transport or "no file">; taking the standard link`) |
| `/rotor/session/new: the reply has no radioSessionId` | `startWave` |
| `the code has expired, start again` | `DeviceLogin`: the device code expired |
| the server's `error_description` or `error`, else Qt's error text | other `DeviceLogin` failures |

## Not here

- Feeding a track's bytes to the engine, preloading the next track, the play queue, the
  endless-wave "more" hook, cover images: [src/core](../core/README.md) (`Player`, `CoverCache`).
- The token file's location, the Yaamp `token.json` paths, when a token is saved, the wait for
  `postsSettled` on quit: [src/app](../app/README.md).
- The login dialog (showing the code, the paste field, opening the browser) and the wave glue in
  the library menu (which batch a track came from, the last 5 queued ids sent to `moreWave`, the
  station being the first seed): [src/ui](../ui/README.md).
- `Core::Track`, built from `Track` by [src/sources/yandex](../sources/yandex/README.md), and the
  MPRIS and SMTC metadata built from it: [src/integrations](../integrations/README.md).
- Tests: `tests/yandex_test.cpp` (pure functions: signing, variant choice, tokens, track parsing;
  and `Download` against `Tests::MockHttpServer`) and `tests/library_test.cpp` (every endpoint
  against `Tests::MockHttpServer` in `tests/support/`). The responses they serve and what parsing
  must give are shared with the Android app in `spec/fixtures/yandex` and `spec/expected/yandex`
  ([tests](../../tests/README.md#spec-fixtures)).
