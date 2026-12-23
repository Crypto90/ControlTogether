<?php
// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// ControlTogether public rooms.
//
// A list of sessions whose hosts want them to be found: a title, a language, the
// game that runs, how many play. A host's app puts its room on the list while it
// shares and takes it off when it stops; anybody can read the list, in the app or
// on the web page, and join a room from it.
//
// The list only says how to find a room. Joining works like with an invite, and
// nothing of a session ever passes through this file. A listed invite names no
// address: the host is found through the meeting point, so the list does not
// publish anybody's address either. It stores no IP addresses and writes no log
// of its own. With PSRPT_ROOMS_STATS_DIR set it counts, per day, how many rooms
// were listed: numbers only, nothing about which room or who.
//
// One file, no dependencies, PHP 7.4 or newer. README.md next to it says how to
// install it. The project: https://github.com/Crypto90/ControlTogether
//
// Reading the list (GET):
//     ?v=1
//   answer (application/json):
//     {"v":1,"poll":15000,"rooms":[{"id","title","lang","game","host","players","max",
//      "policy","control","web","invite","proto","title_id","console","cover","initials","twitch","preview","since",
//      "supporter","pad"}, ...]}
//   "preview" is 0, or when the room's host last sent a picture of its game (Unix time).
//   "supporter": the host supports the project (it sent a valid supporter key); those rooms come first.
//   "pad": the host's controller in their look, or null (docs/controller-skins.md "Where friends see it"):
//   {"kind":"colour","colour":"PS5 (cosmic red)","own":"Xbox (white)","shape":"xb"} or
//   {"kind":"skin","id":"night-drive","shape":"ds"} ("own" only where the shape has a colour of its own).
//   The picture itself (image/jpeg):
//     ?v=1&preview=<id>&t=<that time>
//   "faces": for each player (as "initials"), the name of their picture, or "" for none;
//   a picture (image/jpeg):
//     ?v=1&face=<id>&h=<that name>
//
// A host (POST, form fields):
//     v=1 action=announce id=<16 hex> token=<32 hex> title= lang= game= host= players= max=
//         policy=ask|watch|open control=all|turns|host|each web=0|1 invite=<psrpt://-/KEY[?meet=...]>
//         proto=<protocol version>
//         title_id=<CUSA12345|PPSA12345, optional> cover=<https://image.api.playstation.com/..., optional>
//         console=<ps5|ps4|pc|xbox: what the game runs on, optional>
//         gc=<1: that computer is a game computer (controltogether-host, docs/game-computer.md), optional>
//         initials=<one letter or digit (or "?") for each player, the host first, optional>
//         twitch=<the Twitch logins of the players who stream there right now and want it shown,
//                 the host first, comma-separated, at most 17, optional>
//         supporter=<the host's supporter key (docs/supporters.md), optional>
//         pad=<the host's controller as the list has it ("pad" above), JSON, optional>
//         pad_proof=<for a skin: the host's ownership proof of it (psrpt-o1..., docs/controller-skins.md)>
//         pad_sig=<for a skin: the installation's signature (base64url) of "psrpt-own1 skin in this room"
//                  followed by the room's id and the skin's id, with the key the proof names>
//   (control: everybody plays at once, one at a time, only the host, or each player on a controller of
//   their own (a game on the host's computer). A cover can only be
//   a picture on Sony's image server, so that the list never makes a viewer load anything else.
//   A supporter key is checked as the room links check it, with the project's public key alone; the
//   room keeps only the mark, never the key. Without a valid one the room is listed as before.
//   A skin is listed with the room when its proof and signature hold, or in a supporter's room (a
//   supporter has every skin); a free colour always. Anything else lists the room without one.)
//     v=1 action=preview id=<16 hex> token=<32 hex> image=<JPEG, base64url without padding>
//   (a small picture of the game, at most 640x360 and PSRPT_ROOMS_PREVIEW_MAX bytes; only for a
//   room that is on the list, and at most one every half PSRPT_ROOMS_PREVIEW_MS)
//     v=1 action=faces id=<16 hex> token=<32 hex> faces=<for each player as in initials: a JPEG of
//         at most 128x128 and PSRPT_ROOMS_FACE_MAX bytes, base64url without padding, or nothing; comma-separated>
//     v=1 action=remove id=<16 hex> token=<32 hex>
//   answer: {"v":1,"ok":true,"poll":15000,"preview":45000} or {"v":1,"ok":false,"error":"..."}
//   ("preview": how often a host sends a picture, in milliseconds; 0 for none)
//
// The first announce of an id keeps a hash of its token: only that host can change
// or remove its room afterwards. A room that is not announced again disappears.
//
// Room codes (docs/room-codes.md): twelve digits a host can tell somebody instead of an invite,
// for any session, listed or not. The host's app keeps its invite here sealed under an alias
// worked out from the code; this file never sees the code or the invite, and lists nothing.
//   A host (POST):
//     v=1 action=code alias=<64 hex> token=<32 hex> data=<the sealed invite, base64url without padding>
//     v=1 action=uncode alias=<64 hex> token=<32 hex>
//   answer: {"v":1,"ok":true,"refresh":60000} ("refresh": how often the host sends it again, in
//   milliseconds; a code not sent again for PSRPT_ROOMS_CODE_TTL seconds leads nowhere)
//   Whoever has the code (GET):
//     ?v=1&code=<64 hex: the alias>
//   answer: {"v":1,"ok":true,"data":"..."}, or {"v":1,"ok":false,"error":"no room has this code"}
//   (404), or "too many codes tried" (429: PSRPT_ROOMS_CODE_LOOKUPS_PER_HOUR from one address,
//   found or not, so that guessing one stays hopeless).

declare(strict_types=1);

// ------------------------------------------------------------------ settings
//
// Each one can also be set as an environment variable of the same name, or in a file
// psrpt_rooms.config.php next to this one that returns them as an array, for example
//     <?php return ['PSRPT_ROOMS_DIR' => '/var/lib/psrpt-rooms', 'PSRPT_ROOMS_PER_ADDRESS' => 4];
// (an environment variable wins over the file, the file over the value here), so that this file
// can be replaced by a newer one as it is.

/** Folder for the rooms. Empty: "psrpt-rooms" in the system's temporary folder. Must not be reachable from the web. */
const PSRPT_ROOMS_DIR = '';
/** Seconds a room stays listed when its host does not announce it again. */
const PSRPT_ROOMS_TTL = 45;
/** How often a host announces its room, in milliseconds, and how often a list is worth reading again. */
const PSRPT_ROOMS_POLL_MS = 15000;
/** Rooms on the list at the same time. One takes about 600 bytes, and its picture up to PSRPT_ROOMS_PREVIEW_MAX. */
const PSRPT_ROOMS_MAX = 500;
/** Players in one room at most, the host with them: the app's kMaxGuests + 1 (16 guests through a relay). */
const PSRPT_ROOMS_MAX_PLAYERS = 17;
/** How often a host sends a picture of its game, in milliseconds. 0: no pictures, the list shows covers only. */
const PSRPT_ROOMS_PREVIEW_MS = 45000;
/** Largest picture taken, in bytes (a 320x180 JPEG is about 10 to 20 KB). */
const PSRPT_ROOMS_PREVIEW_MAX = 49152;
/** Largest player picture taken, in bytes (a 64x64 JPEG is about 2 to 4 KB). */
const PSRPT_ROOMS_FACE_MAX = 8192;
/**
 * For the web page, which is served from somewhere else: the header
 * "Access-Control-Allow-Origin". '*' for every page (fine: there are no cookies here
 * and the list is public anyway), an address such as 'https://example.org' for that
 * page only, empty for none (when a reverse proxy adds it already).
 */
const PSRPT_ROOMS_CORS = '';
/**
 * Web pages that may use this list from a browser, comma-separated origins such as
 * 'https://example.org'. Empty: every page. A browser says which page a request comes from
 * ("Origin"); one from any other page is refused with 403. The app sends no Origin and is never
 * refused by this. Another project's page (a fork) is meant to use a list of its own.
 */
const PSRPT_ROOMS_ORIGINS = '';
/**
 * Rooms that one address may have on the list at the same time; 0: no limit. Keeps one address
 * from filling the list. Counted under a keyed hash of the address that changes every day and
 * goes with the room; the address itself is written nowhere. Behind a reverse proxy name the
 * header with the client's address in PSRPT_ROOMS_CLIENT_HEADER, or everybody counts as one.
 */
const PSRPT_ROOMS_PER_ADDRESS = 0;
/** The header a reverse proxy passes the client's address in ('X-Forwarded-For', 'X-Real-IP'); empty: the connection's own. */
const PSRPT_ROOMS_CLIENT_HEADER = '';
/**
 * The project's public key for supporter keys (base64url, 32 bytes), as the room links have it.
 * A room whose host sends a valid key is marked as a supporter's and comes first. Empty: no room is.
 */
const PSRPT_SUPPORTER_PUBKEY = '';
/** A file with withdrawn supporter ids, one per line: the room links' own. Empty: none. */
const PSRPT_SUPPORTER_REVOKED = '';
/**
 * The public half of the looks server's key for ownership proofs (base64url, 32 bytes), as the
 * apps have it (PSRPT_PROOF_PUBKEY in CMakeLists.txt): a room shows its host's skin when the host
 * proves owning it. Empty: only supporters' rooms show skins.
 */
const PSRPT_PROOF_PUBKEY = '';
/**
 * Folder for a count of each day, one small file per day (UTC): how many rooms were listed (and of
 * them supporters' rooms, and on which kind of console), and the most rooms and players at once.
 * Numbers only: no title, game, name, id or address. Empty: nothing is counted. Must not be
 * reachable from the web.
 */
const PSRPT_ROOMS_STATS_DIR = '';
/** Seconds a room code leads to its session when its host does not send it again. */
const PSRPT_ROOMS_CODE_TTL = 180;
/** How often a host sends its room code again, in milliseconds. */
const PSRPT_ROOMS_CODE_MS = 60000;
/** Room codes kept at the same time. One takes about 1 KB. */
const PSRPT_ROOMS_CODES_MAX = 2000;
/**
 * Room codes one address may look up in an hour, found or not: with a trillion codes, guessing
 * one that leads somewhere stays hopeless. Counted as the limit of rooms per address is, under a
 * keyed hash of the address; the address itself is written nowhere.
 */
const PSRPT_ROOMS_CODE_LOOKUPS_PER_HOUR = 20;
/** Room codes one address may send in an hour (a host sends its own once a minute). */
const PSRPT_ROOMS_CODE_PUTS_PER_HOUR = 600;

/** The settings of psrpt_rooms.config.php next to this file, if there is one. */
function psrpt_rooms_config(): array
{
    static $config = null;
    if ($config === null) {
        $file = __DIR__ . DIRECTORY_SEPARATOR . 'psrpt_rooms.config.php';
        $read = is_file($file) ? include $file : [];
        $config = is_array($read) ? $read : [];
    }
    return $config;
}

/** A setting from the environment, the config file or the default; '' when none of them has it. */
function psrpt_rooms_raw_setting(string $name): string
{
    $value = getenv($name);
    if ($value === false || $value === '') {
        $config = psrpt_rooms_config();
        $value = isset($config[$name]) && is_scalar($config[$name]) ? (string) $config[$name] : '';
    }
    return $value;
}

function psrpt_rooms_setting(string $name, $default)
{
    $value = psrpt_rooms_raw_setting($name);
    if ($value === '') {
        return $default;
    }
    return is_int($default) ? max(1, (int) $value) : $value;
}

/** How often a host sends a picture, 0 for never; unlike the other numbers this one may be 0. */
function psrpt_rooms_preview_ms(): int
{
    $value = psrpt_rooms_raw_setting('PSRPT_ROOMS_PREVIEW_MS');
    $ms = $value === '' ? PSRPT_ROOMS_PREVIEW_MS : (int) $value;
    return $ms <= 0 ? 0 : max(15000, $ms);
}

/** Rooms one address may list at once, 0 for no limit (may be 0 as well). */
function psrpt_rooms_per_address(): int
{
    $value = psrpt_rooms_raw_setting('PSRPT_ROOMS_PER_ADDRESS');
    return max(0, $value === '' ? PSRPT_ROOMS_PER_ADDRESS : (int) $value);
}

/** Whether the request may come in: from the app (no Origin), or from a page on the list. */
function psrpt_rooms_origin_allowed(): bool
{
    $list = trim((string) psrpt_rooms_setting('PSRPT_ROOMS_ORIGINS', PSRPT_ROOMS_ORIGINS));
    $origin = $_SERVER['HTTP_ORIGIN'] ?? null;
    if ($list === '' || !is_string($origin)) {
        return true;
    }
    foreach (explode(',', $list) as $allowed) {
        if (strcasecmp(rtrim(trim($allowed), '/'), $origin) === 0) {
            return true;
        }
    }
    return false;
}

/** An IPv4 address as it is, also where a listener for both families gives it as IPv6 ("::ffff:192.0.2.1"). */
function psrpt_rooms_plain_address(string $address): string
{
    $bytes = filter_var($address, FILTER_VALIDATE_IP, FILTER_FLAG_IPV6) !== false ? (string) inet_pton($address) : '';
    return strncmp($bytes, str_repeat("\0", 10) . "\xff\xff", 12) === 0 ? (string) inet_ntop(substr($bytes, 12)) : $address;
}

/**
 * Who announces, for the limit per address: a keyed hash of the client's address that changes
 * every day (the key is a random file in the folder). IPv6 by its first 64 bits.
 */
function psrpt_rooms_announcer(string $dir): string
{
    $address = '';
    $header = (string) psrpt_rooms_setting('PSRPT_ROOMS_CLIENT_HEADER', PSRPT_ROOMS_CLIENT_HEADER);
    if ($header !== '') {
        $passed = $_SERVER['HTTP_' . strtoupper(str_replace('-', '_', $header))] ?? '';
        $list = explode(',', is_string($passed) ? $passed : '');
        $address = trim((string) end($list));
    }
    if (filter_var($address, FILTER_VALIDATE_IP) === false) {
        $address = (string) ($_SERVER['REMOTE_ADDR'] ?? '');
    }
    $address = psrpt_rooms_plain_address($address);
    if (filter_var($address, FILTER_VALIDATE_IP, FILTER_FLAG_IPV6) !== false) {
        $address = bin2hex(substr((string) inet_pton($address), 0, 8));
    }
    $key_path = $dir . DIRECTORY_SEPARATOR . 'key';
    $key = @file_get_contents($key_path);
    if (!is_string($key) || strlen($key) !== 32) {
        $key = random_bytes(32);
        $temp = $key_path . '.' . bin2hex(random_bytes(4)) . '.tmp';
        if (@file_put_contents($temp, $key) === false || !@rename($temp, $key_path)) {
            @unlink($temp);
        }
        $kept = @file_get_contents($key_path);
        $key = is_string($kept) && strlen($kept) === 32 ? $kept : $key;
    }
    return hash_hmac('sha256', gmdate('Y-m-d') . ' ' . $address, $key);
}

function psrpt_rooms_cors(): void
{
    $cors = (string) psrpt_rooms_setting('PSRPT_ROOMS_CORS', PSRPT_ROOMS_CORS);
    if ($cors !== '' && preg_match('/^(\*|https?:\/\/[A-Za-z0-9.:\[\]-]+)$/', $cors)) {
        header('Access-Control-Allow-Origin: ' . $cors);
    }
}

function psrpt_rooms_answer(int $status, array $body): void
{
    http_response_code($status);
    header('Content-Type: application/json; charset=utf-8');
    header('Cache-Control: no-store');
    header('X-Content-Type-Options: nosniff');
    header('X-Robots-Tag: noindex, nofollow');
    psrpt_rooms_cors();
    echo json_encode(['v' => 1] + $body, JSON_UNESCAPED_UNICODE | JSON_UNESCAPED_SLASHES);
    exit;
}

function psrpt_rooms_dir(): ?string
{
    $dir = (string) psrpt_rooms_setting('PSRPT_ROOMS_DIR', PSRPT_ROOMS_DIR);
    if ($dir === '') {
        $dir = rtrim(sys_get_temp_dir(), '/\\') . DIRECTORY_SEPARATOR . 'psrpt-rooms';
    }
    if (!is_dir($dir) && !@mkdir($dir, 0700, true) && !is_dir($dir)) {
        return null;
    }
    return is_writable($dir) ? $dir : null;
}

/**
 * A line of text as a person wrote it: valid UTF-8, no control characters, spaces
 * collapsed, at most $most characters. Null if it is not text at all. ‹ and › stand for
 * < and >.
 */
function psrpt_rooms_text($value, int $most): ?string
{
    if (!is_string($value) || strlen($value) > 4 * $most + 16 || !mb_check_encoding($value, 'UTF-8')) {
        return null;
    }
    $value = preg_replace('/[\x{0000}-\x{001F}\x{007F}-\x{009F}\x{200B}-\x{200F}\x{202A}-\x{202E}\x{2066}-\x{2069}]/u', ' ', $value);
    $value = trim((string) preg_replace('/\s+/u', ' ', (string) $value));
    if (mb_strlen($value, 'UTF-8') > $most) {
        $value = rtrim(mb_substr($value, 0, $most, 'UTF-8'));
    }
    return strtr($value, ['<' => "\u{2039}", '>' => "\u{203A}"]);
}

function psrpt_rooms_int($value, int $low, int $high): ?int
{
    if (!is_string($value) || !preg_match('/^[0-9]{1,3}$/', $value)) {
        return null;
    }
    $number = (int) $value;
    return $number >= $low && $number <= $high ? $number : null;
}

function psrpt_rooms_b64($text): ?string
{
    if (!is_string($text) || !preg_match('/^[A-Za-z0-9_-]+$/', $text)) {
        return null;
    }
    $bin = base64_decode(strtr($text, '-_', '+/'), true);
    return $bin === false ? null : $bin;
}

/**
 * A supporter key's id and expiry when it is valid now; a string saying why not otherwise.
 * Exactly what the room links take (psrpt_links_supporter() in server/links/psrpt_links.php)
 * and coplay's CheckSupporterKey() (supporter.h). Only the answer is used: the key, and its id,
 * are kept nowhere and written to no log.
 *
 * @return array{id: string, exp: int}|string
 */
function psrpt_rooms_supporter($key)
{
    if (!function_exists('sodium_crypto_sign_verify_detached')) {
        return 'this server cannot check supporter keys (PHP without sodium)';
    }
    $pub = psrpt_rooms_b64((string) psrpt_rooms_setting('PSRPT_SUPPORTER_PUBKEY', PSRPT_SUPPORTER_PUBKEY));
    if ($pub === null || strlen($pub) !== SODIUM_CRYPTO_SIGN_PUBLICKEYBYTES) {
        return 'this server takes no supporter keys';
    }
    if (!is_string($key) || strlen($key) > 200 || strncmp($key, 'psrpt-s1.', 9) !== 0) {
        return 'this is not a supporter key';
    }
    $parts = explode('.', substr($key, 9));
    if (count($parts) !== 2) {
        return 'this is not a supporter key';
    }
    $payload = psrpt_rooms_b64($parts[0]);
    $sig = psrpt_rooms_b64($parts[1]);
    if ($payload === null || $sig === null || strlen($sig) !== SODIUM_CRYPTO_SIGN_BYTES
        || !preg_match('/^\{"v":1,"id":"([0-9a-f]{16})","exp":([1-9][0-9]{0,11})\}$/', $payload, $m)) {
        return 'this is not a supporter key';
    }
    if (!sodium_crypto_sign_verify_detached($sig, $payload, $pub)) {
        return 'this key was not made by the project';
    }
    $revoked_file = (string) psrpt_rooms_setting('PSRPT_SUPPORTER_REVOKED', PSRPT_SUPPORTER_REVOKED);
    if ($revoked_file !== '' && is_file($revoked_file)) {
        $revoked = file($revoked_file, FILE_IGNORE_NEW_LINES | FILE_SKIP_EMPTY_LINES) ?: [];
        if (in_array($m[1], array_map('trim', $revoked), true)) {
            return 'this key was withdrawn';
        }
    }
    if ((int) $m[2] <= time()) {
        return 'this key has run out';
    }
    return ['id' => $m[1], 'exp' => (int) $m[2]];
}

/**
 * The host's controller in their look, as the friends' profiles have it (web/js/friends/pad.js):
 * a free colour on a controller's shape, or a skin. A skin needs a supporter's room (a supporter
 * has every skin) or psrpt_rooms_owns_skin(). Null for none, and for anything that is not one.
 *
 * @return array<string, string>|null
 */
function psrpt_rooms_pad($json, string $room_id, bool $supporter, $proof, $sig): ?array
{
    if (!is_string($json) || $json === '' || strlen($json) > 300) {
        return null;
    }
    $pad = json_decode($json, true);
    if (!is_array($pad)) {
        return null;
    }
    $shape = $pad['shape'] ?? 'ds';
    $shape = in_array($shape, ['ds', 'ds4', 'xb'], true) ? $shape : 'ds';
    $kind = $pad['kind'] ?? '';
    if ($kind === 'colour') {
        $colour = $pad['colour'] ?? '';
        if (!is_string($colour) || !preg_match('/^PS5( \([a-z0-9 ]{1,30}\))?$/', $colour)) {
            return null;
        }
        $out = ['kind' => 'colour', 'colour' => $colour];
        // The PS4's or the Xbox controller's own free colour, for that shape only
        $own = $pad['own'] ?? '';
        $named = $shape === 'xb' ? 'Xbox' : ($shape === 'ds4' ? 'PS4' : '');
        if ($named !== '' && is_string($own) && preg_match('/^' . $named . '( \([a-z0-9 ]{1,30}\))?$/', $own)) {
            $out['own'] = $own;
        }
        $out['shape'] = $shape;
        return $out;
    }
    $id = $pad['id'] ?? '';
    if ($kind !== 'skin' || !is_string($id) || !preg_match('/^[a-z0-9][a-z0-9-]{0,39}$/', $id)) {
        return null;
    }
    if (!$supporter && !psrpt_rooms_owns_skin($id, $room_id, $proof, $sig)) {
        return null;
    }
    return ['kind' => 'skin', 'id' => $id, 'shape' => $shape];
}

/**
 * Whether the host owns the skin `$id`: its ownership proof (the looks server's, psrpt_looks_proofs(),
 * checked with PSRPT_PROOF_PUBKEY: this skin, not run out) and the signature of the installation the
 * proof names over this room and this skin. A proof that went to a host with a hello (coplay's
 * OwnershipChallenge) is of no use here without the installation's own key.
 */
function psrpt_rooms_owns_skin(string $id, string $room_id, $proof, $sig): bool
{
    if (!function_exists('sodium_crypto_sign_verify_detached')) {
        return false;
    }
    $pub = psrpt_rooms_b64((string) psrpt_rooms_setting('PSRPT_PROOF_PUBKEY', PSRPT_PROOF_PUBKEY));
    if ($pub === null || strlen($pub) !== SODIUM_CRYPTO_SIGN_PUBLICKEYBYTES) {
        return false;
    }
    if (!is_string($proof) || strlen($proof) > 600 || strncmp($proof, 'psrpt-o1.', 9) !== 0 || !is_string($sig)) {
        return false;
    }
    $parts = explode('.', substr($proof, 9));
    if (count($parts) !== 2) {
        return false;
    }
    $payload = psrpt_rooms_b64($parts[0]);
    $proof_sig = psrpt_rooms_b64($parts[1]);
    if ($payload === null || $proof_sig === null || strlen($proof_sig) !== SODIUM_CRYPTO_SIGN_BYTES
        || !preg_match('/^\{"v":1,"inst":"([A-Za-z0-9_-]{43})","item":"skin:([a-z0-9][a-z0-9-]{0,39})","iat":[1-9][0-9]{0,11},"exp":([1-9][0-9]{0,11})\}$/', $payload, $m)
        || $m[2] !== $id || (int) $m[3] <= time()
        || !sodium_crypto_sign_verify_detached($proof_sig, $payload, $pub)) {
        return false;
    }
    $inst = psrpt_rooms_b64($m[1]);
    $room_sig = psrpt_rooms_b64($sig);
    return $inst !== null && strlen($inst) === SODIUM_CRYPTO_SIGN_PUBLICKEYBYTES
        && $room_sig !== null && strlen($room_sig) === SODIUM_CRYPTO_SIGN_BYTES
        && sodium_crypto_sign_verify_detached($room_sig, 'psrpt-own1 skin in this room' . $room_id . $id, $inst);
}

/** The picture of a room's game next to the room's file: same name, ".jpg". */
function psrpt_rooms_picture_path(string $room_path): string
{
    return substr($room_path, 0, -strlen('.room')) . '.jpg';
}

/** Which picture each player has (a list of names, "" for none): same name, ".faces". */
function psrpt_rooms_faces_path(string $room_path): string
{
    return substr($room_path, 0, -strlen('.room')) . '.faces';
}

/** A player's picture: the room's name, the picture's own name (16 hex), ".face". */
function psrpt_rooms_face_path(string $room_path, string $name): string
{
    return substr($room_path, 0, -strlen('.room')) . '.' . $name . '.face';
}

/** Everything that belongs to a room, besides the room itself. */
function psrpt_rooms_remove_extras(string $room_path): void
{
    @unlink(psrpt_rooms_picture_path($room_path));
    @unlink(psrpt_rooms_faces_path($room_path));
    foreach (glob(substr($room_path, 0, -strlen('.room')) . '.*.face') ?: [] as $face) {
        @unlink($face);
    }
}

/** A small JPEG of a sensible size, nothing else: it is served to whoever reads the list. */
function psrpt_rooms_jpeg($data, int $most_bytes, int $most_w, int $most_h): bool
{
    if (!is_string($data) || $data === '' || strlen($data) > $most_bytes) {
        return false;
    }
    $info = @getimagesizefromstring($data);
    return $info !== false && ($info[2] ?? 0) === IMAGETYPE_JPEG
        && $info[0] >= 16 && $info[1] >= 16 && $info[0] <= $most_w && $info[1] <= $most_h
        && substr($data, 0, 3) === "\xFF\xD8\xFF" && substr($data, -2) === "\xFF\xD9";
}

/** The rooms that are still there; old files (and the pictures of old rooms) are removed on the way. */
function psrpt_rooms_read(string $dir, int $ttl): array
{
    $rooms = [];
    $now = time();
    foreach (new FilesystemIterator($dir, FilesystemIterator::SKIP_DOTS) as $file) {
        if ($file->isFile() && in_array($file->getExtension(), ['jpg', 'faces', 'face'], true)) {
            // A picture (or the list of pictures) whose room is gone: all start with the room's name
            $room_path = $dir . DIRECTORY_SEPARATOR . substr($file->getFilename(), 0, 64) . '.room';
            if (!is_file($room_path) && $file->getMTime() < $now - $ttl) {
                @unlink($file->getPathname());
            }
            continue;
        }
        if (!$file->isFile() || $file->getExtension() !== 'room') {
            continue;
        }
        if ($file->getMTime() < $now - $ttl) {
            @unlink($file->getPathname());
            psrpt_rooms_remove_extras($file->getPathname());
            continue;
        }
        $room = json_decode((string) @file_get_contents($file->getPathname()), true);
        if (is_array($room) && isset($room['id'], $room['t']) && $now - (int) $room['t'] <= $ttl) {
            $picture = psrpt_rooms_picture_path($file->getPathname());
            $room['preview'] = is_file($picture) ? (int) filemtime($picture) : 0;
            $faces = json_decode((string) @file_get_contents(psrpt_rooms_faces_path($file->getPathname())), true);
            $room['faces'] = is_array($faces) ? $faces : [];
            $rooms[] = $room;
        }
    }
    return $rooms;
}

/** The folder for the day's counts, created on first use; null when nothing is counted. */
function psrpt_rooms_stats_dir(): ?string
{
    $dir = (string) psrpt_rooms_setting('PSRPT_ROOMS_STATS_DIR', PSRPT_ROOMS_STATS_DIR);
    if ($dir === '' || (!is_dir($dir) && !@mkdir($dir, 0700, true) && !is_dir($dir))) {
        return null;
    }
    return is_writable($dir) ? $dir : null;
}

/**
 * Adds to the day's count: $add to what is there, $most kept as the day's highest. Never in the way
 * of a room: what cannot be counted is not counted.
 */
function psrpt_rooms_count(string $stats, array $add, array $most = []): void
{
    $day = gmdate('Y-m-d');
    $handle = @fopen($stats . DIRECTORY_SEPARATOR . 'rooms-' . $day . '.json', 'c+');
    if (!$handle) {
        return;
    }
    if (flock($handle, LOCK_EX)) {
        $read = json_decode((string) stream_get_contents($handle), true);
        $counts = ['v' => 1, 'day' => $day, 'rooms' => 0, 'supporter_rooms' => 0, 'peak_rooms' => 0, 'peak_players' => 0,
            'on_ps5' => 0, 'on_ps4' => 0, 'on_pc' => 0, 'on_xbox' => 0, 'on_unknown' => 0, 'on_gc' => 0];
        foreach (is_array($read) ? $read : [] as $name => $value) {
            if (isset($counts[$name]) && is_int($value) && $name !== 'v') {
                $counts[$name] = $value;
            }
        }
        $counts['day'] = $day;
        foreach ($add as $name => $value) {
            $counts[$name] += $value;
        }
        foreach ($most as $name => $value) {
            $counts[$name] = max($counts[$name], $value);
        }
        rewind($handle);
        ftruncate($handle, 0);
        fwrite($handle, json_encode($counts));
        fflush($handle);
        flock($handle, LOCK_UN);
    }
    fclose($handle);
}

/** The rooms on the list right now and the players in them, without touching anything. */
function psrpt_rooms_now(string $dir, int $ttl): array
{
    $now = time();
    $rooms = 0;
    $players = 0;
    foreach (new FilesystemIterator($dir, FilesystemIterator::SKIP_DOTS) as $file) {
        if (!$file->isFile() || $file->getExtension() !== 'room' || $file->getMTime() < $now - $ttl) {
            continue;
        }
        $room = json_decode((string) @file_get_contents($file->getPathname()), true);
        if (is_array($room) && isset($room['t'], $room['players']) && $now - (int) $room['t'] <= $ttl) {
            $rooms++;
            $players += (int) $room['players'];
        }
    }
    return ['rooms' => $rooms, 'players' => $players];
}

// ------------------------------------------------------------------ room codes

/** Where a room code's sealed invite is kept: named after a hash of its alias. */
function psrpt_rooms_code_path(string $dir, string $alias): string
{
    return $dir . DIRECTORY_SEPARATOR . basename(hash('sha256', 'code ' . $alias)) . '.code';
}

/** A room code that its host still sends, or null. */
function psrpt_rooms_code_read(string $path, int $ttl): ?array
{
    if (!is_file($path) || filemtime($path) < time() - $ttl) {
        return null;
    }
    $entry = json_decode((string) @file_get_contents($path), true);
    if (!is_array($entry) || !is_string($entry['data'] ?? null) || !is_string($entry['token'] ?? null)
        || time() - (int) ($entry['t'] ?? 0) > $ttl) {
        return null;
    }
    return $entry;
}

/**
 * Counts one more $what for the client's address in this hour: true while there were fewer than
 * $most, false after that, null when nothing can be counted. Under a hash of the keyed hash that
 * the limit of rooms per address uses; an hour's counts go when the next hour begins.
 */
function psrpt_rooms_take(string $dir, string $what, int $most): ?bool
{
    $hour = intdiv(time(), 3600);
    $folder = $dir . DIRECTORY_SEPARATOR . 'rate-' . $hour;
    if (!is_dir($folder)) {
        if (!@mkdir($folder, 0700) && !is_dir($folder)) {
            return null;
        }
        foreach (glob($dir . DIRECTORY_SEPARATOR . 'rate-*', GLOB_ONLYDIR) ?: [] as $old) {
            if ($old !== $folder) {
                foreach (glob($old . DIRECTORY_SEPARATOR . '*') ?: [] as $file) {
                    @unlink($file);
                }
                @rmdir($old);
            }
        }
    }
    $path = $folder . DIRECTORY_SEPARATOR . hash('sha256', $what . ' ' . psrpt_rooms_announcer($dir));
    $handle = @fopen($path, 'c+');
    if (!$handle) {
        return null;
    }
    if (!flock($handle, LOCK_EX)) {
        fclose($handle);
        return null;
    }
    $count = (int) stream_get_contents($handle);
    $taken = $count < $most;
    if ($taken) {
        rewind($handle);
        ftruncate($handle, 0);
        fwrite($handle, (string) ($count + 1));
        fflush($handle);
    }
    flock($handle, LOCK_UN);
    fclose($handle);
    return $taken;
}

// ------------------------------------------------------------------ the request

if (!psrpt_rooms_origin_allowed()) {
    psrpt_rooms_answer(403, ['ok' => false, 'error' => 'this page may not use this list: a page of its own runs its own (one PHP file)']);
}

$ttl = (int) psrpt_rooms_setting('PSRPT_ROOMS_TTL', PSRPT_ROOMS_TTL);
$poll = (int) psrpt_rooms_setting('PSRPT_ROOMS_POLL_MS', PSRPT_ROOMS_POLL_MS);
$max_rooms = (int) psrpt_rooms_setting('PSRPT_ROOMS_MAX', PSRPT_ROOMS_MAX);
// A room has to outlive the pause between two announcements of its host
$ttl = max($ttl, (int) ceil($poll * 3 / 1000));
$preview_ms = psrpt_rooms_preview_ms();
$preview_max = (int) psrpt_rooms_setting('PSRPT_ROOMS_PREVIEW_MAX', PSRPT_ROOMS_PREVIEW_MAX);
$face_max = (int) psrpt_rooms_setting('PSRPT_ROOMS_FACE_MAX', PSRPT_ROOMS_FACE_MAX);
$code_ms = (int) psrpt_rooms_setting('PSRPT_ROOMS_CODE_MS', PSRPT_ROOMS_CODE_MS);
// A code has to outlive the pause between two sends of its host
$code_ttl = max((int) psrpt_rooms_setting('PSRPT_ROOMS_CODE_TTL', PSRPT_ROOMS_CODE_TTL), (int) ceil($code_ms * 2 / 1000));

$dir = psrpt_rooms_dir();
if ($dir === null) {
    psrpt_rooms_answer(503, ['ok' => false, 'error' => 'the list has nowhere to keep rooms']);
}

$method = $_SERVER['REQUEST_METHOD'] ?? 'GET';
if ($method !== 'POST') {
    if (($_GET['v'] ?? '1') !== '1') {
        psrpt_rooms_answer(200, ['ok' => false, 'error' => 'this list only knows version 1 of the protocol', 'rooms' => []]);
    }
    if (isset($_GET['code'])) {
        // What a room code stands for, sealed: anybody with the alias may ask, a few times an hour
        $alias = $_GET['code'];
        if (!is_string($alias) || !preg_match('/^[0-9a-f]{64}$/', $alias)) {
            psrpt_rooms_answer(400, ['ok' => false, 'error' => 'malformed request']);
        }
        $taken = psrpt_rooms_take($dir, 'code lookup', (int) psrpt_rooms_setting('PSRPT_ROOMS_CODE_LOOKUPS_PER_HOUR', PSRPT_ROOMS_CODE_LOOKUPS_PER_HOUR));
        if ($taken === null) {
            psrpt_rooms_answer(503, ['ok' => false, 'error' => 'the list cannot look codes up right now']);
        }
        if (!$taken) {
            $retry = 3600 - time() % 3600;
            header('Retry-After: ' . $retry);
            psrpt_rooms_answer(429, ['ok' => false, 'error' => 'too many codes tried', 'code' => 'rate_limited', 'retry' => $retry]);
        }
        $entry = psrpt_rooms_code_read(psrpt_rooms_code_path($dir, $alias), $code_ttl);
        if ($entry === null) {
            psrpt_rooms_answer(404, ['ok' => false, 'error' => 'no room has this code']);
        }
        psrpt_rooms_answer(200, ['ok' => true, 'data' => $entry['data']]);
    }
    if (isset($_GET['preview']) || isset($_GET['face'])) {
        // The picture of a room that is on the list, or of one of its players
        $id = $_GET['preview'] ?? $_GET['face'];
        $name = $_GET['h'] ?? '';
        if (!is_string($id) || !preg_match('/^[0-9a-f]{16}$/', $id)
            || (isset($_GET['face']) && (!is_string($name) || !preg_match('/^[0-9a-f]{16}$/', $name)))) {
            psrpt_rooms_answer(400, ['ok' => false, 'error' => 'malformed request']);
        }
        // basename(): what a request sends never names a folder (a hash, and 16 checked hex digits, cannot either)
        $room_path = $dir . DIRECTORY_SEPARATOR . basename(hash('sha256', $id)) . '.room';
        $picture = isset($_GET['face']) ? psrpt_rooms_face_path($room_path, basename($name)) : psrpt_rooms_picture_path($room_path);
        $data = (is_file($room_path) && filemtime($room_path) >= time() - $ttl && is_file($picture))
            ? @file_get_contents($picture) : false;
        if ($data === false || $data === '') {
            psrpt_rooms_answer(404, ['ok' => false, 'error' => 'no picture']);
        }
        header('Content-Type: image/jpeg');
        header('Content-Length: ' . strlen($data));
        // Its address names the picture's time (t=) or its content (h=), so a copy can be kept
        header('Cache-Control: public, max-age=600');
        header('X-Content-Type-Options: nosniff');
        header("Content-Security-Policy: default-src 'none'");
        header('X-Robots-Tag: noindex, nofollow');
        psrpt_rooms_cors();
        echo $data; // nosemgrep: php.lang.security.injection.echoed-request.echoed-request - a stored JPEG, checked when it came, served as image/jpeg with nosniff and default-src 'none'
        exit;
    }
    $now = time();
    $list = [];
    foreach (psrpt_rooms_read($dir, $ttl) as $room) {
        $list[] = [
            'id' => $room['id'],
            'title' => $room['title'],
            'lang' => $room['lang'],
            'game' => $room['game'],
            'host' => $room['host'],
            'players' => $room['players'],
            'max' => $room['max'],
            'policy' => $room['policy'],
            'control' => $room['control'] ?? 'all',
            'web' => $room['web'],
            'invite' => $room['invite'],
            'proto' => $room['proto'],
            'title_id' => $room['title_id'] ?? '',
            'console' => $room['console'] ?? '',
            'cover' => $room['cover'] ?? '',
            'initials' => $room['initials'] ?? '',
            // A channel name only, never an address: the pages build the link to twitch.tv themselves
            'twitch' => $room['twitch'] ?? [],
            'faces' => $room['faces'] ?? [],
            'preview' => $preview_ms > 0 ? (int) ($room['preview'] ?? 0) : 0,
            'since' => max(0, $now - (int) $room['created']),
            // Its host sent a valid supporter key with its last announcement (only the mark is kept)
            'supporter' => ($room['supporter'] ?? false) === true,
            // The host's controller, as checked with its last announcement
            'pad' => is_array($room['pad'] ?? null) ? $room['pad'] : null,
        ];
    }
    // The ones that have room for more first, supporters' rooms first among them, then the ones
    // that have been open longest
    usort($list, function (array $a, array $b): int {
        $full_a = $a['players'] >= $a['max'] ? 1 : 0;
        $full_b = $b['players'] >= $b['max'] ? 1 : 0;
        return $full_a <=> $full_b ?: (int) $b['supporter'] <=> (int) $a['supporter'] ?: $b['since'] <=> $a['since'];
    });
    psrpt_rooms_answer(200, ['ok' => true, 'poll' => $poll, 'rooms' => $list]);
}

$version = $_POST['v'] ?? '';
$action = $_POST['action'] ?? '';
if ($action === 'code' || $action === 'uncode') {
    // A host's room code: its invite sealed under the code's alias, sent again while it hosts
    $alias = $_POST['alias'] ?? '';
    $token = $_POST['token'] ?? '';
    $data = $_POST['data'] ?? '';
    if (!is_string($version) || !is_string($alias) || !is_string($token) || !is_string($data)
        || !preg_match('/^[0-9a-f]{64}$/', $alias) || !preg_match('/^[0-9a-f]{32}$/', $token)
        || ($action === 'code' && (!preg_match('/^[A-Za-z0-9_-]{38,2800}$/', $data) || strlen($data) % 4 === 1))) {
        psrpt_rooms_answer(400, ['ok' => false, 'error' => 'malformed request']);
    }
    if ($version !== '1') {
        psrpt_rooms_answer(200, ['ok' => false, 'error' => 'this list only knows version 1 of the protocol']);
    }
    $path = psrpt_rooms_code_path($dir, $alias);
    $token_hash = hash('sha256', $token);
    $existing = psrpt_rooms_code_read($path, $code_ttl);
    if ($existing !== null && !hash_equals($existing['token'], $token_hash)) {
        psrpt_rooms_answer(403, ['ok' => false, 'error' => 'this code belongs to somebody else']);
    }
    if ($action === 'uncode') {
        if ($existing !== null) {
            @unlink($path); // nosemgrep: php.lang.security.injection.tainted-filename.tainted-filename - the codes folder and the alias, 64 hex digits checked above (psrpt_rooms_code_path())
        }
        psrpt_rooms_answer(200, ['ok' => true, 'refresh' => $code_ms]);
    }
    $taken = psrpt_rooms_take($dir, 'code put', (int) psrpt_rooms_setting('PSRPT_ROOMS_CODE_PUTS_PER_HOUR', PSRPT_ROOMS_CODE_PUTS_PER_HOUR));
    if ($taken === null) {
        psrpt_rooms_answer(503, ['ok' => false, 'error' => 'the list cannot keep codes right now']);
    }
    if (!$taken) {
        header('Retry-After: ' . (3600 - time() % 3600));
        psrpt_rooms_answer(429, ['ok' => false, 'error' => 'too many codes from one address', 'code' => 'rate_limited']);
    }
    if ($existing === null) {
        $max_codes = (int) psrpt_rooms_setting('PSRPT_ROOMS_CODES_MAX', PSRPT_ROOMS_CODES_MAX);
        $count = 0;
        foreach (new FilesystemIterator($dir, FilesystemIterator::SKIP_DOTS) as $file) {
            if ($file->isFile() && $file->getExtension() === 'code') {
                if ($file->getMTime() < time() - $code_ttl) {
                    @unlink($file->getPathname());
                } else {
                    $count++;
                }
            }
        }
        if ($count >= $max_codes) {
            header('Retry-After: 60');
            psrpt_rooms_answer(503, ['ok' => false, 'error' => 'the list keeps too many codes, try again in a minute']);
        }
    }
    $temp = $path . '.' . bin2hex(random_bytes(4)) . '.tmp';
    $entry = ['token' => $token_hash, 'data' => $data, 't' => time()];
    if (@file_put_contents($temp, json_encode($entry, JSON_UNESCAPED_SLASHES)) === false || !@rename($temp, $path)) { // nosemgrep: php.lang.security.injection.tainted-filename.tainted-filename - the codes folder and the alias, 64 hex digits checked above (psrpt_rooms_code_path())
        @unlink($temp); // nosemgrep: php.lang.security.injection.tainted-filename.tainted-filename - the codes folder and the alias, 64 hex digits checked above (psrpt_rooms_code_path())
        psrpt_rooms_answer(503, ['ok' => false, 'error' => 'the list cannot keep the code']);
    }
    psrpt_rooms_answer(200, ['ok' => true, 'refresh' => $code_ms]);
}
$id = $_POST['id'] ?? '';
$token = $_POST['token'] ?? '';
if (!is_string($version) || !is_string($action) || !is_string($id) || !is_string($token)
    || !preg_match('/^[0-9a-f]{16}$/', $id) || !preg_match('/^[0-9a-f]{32}$/', $token)
    || !in_array($action, ['announce', 'remove', 'preview', 'faces'], true)) {
    psrpt_rooms_answer(400, ['ok' => false, 'error' => 'malformed request']);
}
if ($version !== '1') {
    psrpt_rooms_answer(200, ['ok' => false, 'error' => 'this list only knows version 1 of the protocol']);
}

// Named after a hash: nothing a client sends becomes part of a path
$path = $dir . DIRECTORY_SEPARATOR . basename(hash('sha256', $id)) . '.room';
$token_hash = hash('sha256', $token);
$existing = null;
if (is_file($path)) {
    $existing = json_decode((string) @file_get_contents($path), true);
    if (!is_array($existing) || time() - (int) ($existing['t'] ?? 0) > $ttl) {
        $existing = null;
    }
}
if ($existing !== null && !hash_equals((string) ($existing['token'] ?? ''), $token_hash)) {
    psrpt_rooms_answer(403, ['ok' => false, 'error' => 'this room belongs to somebody else']);
}

if ($action === 'remove') {
    if ($existing !== null) {
        @unlink($path);
        psrpt_rooms_remove_extras($path);
    }
    psrpt_rooms_answer(200, ['ok' => true, 'poll' => $poll, 'preview' => $preview_ms]);
}

if ($action === 'faces') {
    if ($existing === null) {
        psrpt_rooms_answer(200, ['ok' => false, 'error' => 'announce the room first', 'poll' => $poll, 'preview' => $preview_ms]);
    }
    $list = $_POST['faces'] ?? '';
    if (!is_string($list) || strlen($list) > PSRPT_ROOMS_MAX_PLAYERS * ((int) ceil($face_max * 4 / 3) + 5) || !preg_match('/^[A-Za-z0-9_,-]*$/', $list)) {
        psrpt_rooms_answer(400, ['ok' => false, 'error' => 'malformed pictures']);
    }
    $parts = $list === '' ? [] : explode(',', $list);
    if (count($parts) > PSRPT_ROOMS_MAX_PLAYERS) {
        psrpt_rooms_answer(400, ['ok' => false, 'error' => 'malformed pictures']);
    }
    $names = [];
    $pictures = [];
    foreach ($parts as $part) {
        if ($part === '') {
            $names[] = '';
            continue;
        }
        $data = base64_decode(strtr($part, '-_', '+/'), true);
        if (!psrpt_rooms_jpeg($data, $face_max, 128, 128)) {
            psrpt_rooms_answer(400, ['ok' => false, 'error' => 'malformed pictures']);
        }
        $name = basename(substr(hash('sha256', $data), 0, 16));
        $names[] = $name;
        $pictures[$name] = $data;
    }
    // The new pictures, then which player has which, then away with the ones nobody has any more
    foreach ($pictures as $name => $data) {
        $face = psrpt_rooms_face_path($path, basename($name));
        if (is_file($face)) {
            continue;
        }
        $temp = $face . '.' . bin2hex(random_bytes(4)) . '.tmp';
        if (@file_put_contents($temp, $data) === false || !@rename($temp, $face)) {
            @unlink($temp);
            psrpt_rooms_answer(503, ['ok' => false, 'error' => 'the list cannot keep the pictures']);
        }
    }
    $faces_path = psrpt_rooms_faces_path($path);
    $temp = $faces_path . '.' . bin2hex(random_bytes(4)) . '.tmp';
    if (@file_put_contents($temp, json_encode($names)) === false || !@rename($temp, $faces_path)) {
        @unlink($temp);
        psrpt_rooms_answer(503, ['ok' => false, 'error' => 'the list cannot keep the pictures']);
    }
    foreach (glob(substr($path, 0, -strlen('.room')) . '.*.face') ?: [] as $face) {
        $name = substr(basename($face), 65, 16);
        if (!isset($pictures[$name])) {
            @unlink($face);
        }
    }
    psrpt_rooms_answer(200, ['ok' => true, 'poll' => $poll, 'preview' => $preview_ms]);
}

if ($action === 'preview') {
    if ($preview_ms === 0) {
        psrpt_rooms_answer(200, ['ok' => false, 'error' => 'this list takes no pictures', 'poll' => $poll, 'preview' => 0]);
    }
    if ($existing === null) {
        psrpt_rooms_answer(200, ['ok' => false, 'error' => 'announce the room first', 'poll' => $poll, 'preview' => $preview_ms]);
    }
    $picture = psrpt_rooms_picture_path($path);
    if (is_file($picture) && filemtime($picture) > time() - (int) floor($preview_ms / 2000)) {
        header('Retry-After: ' . (int) ceil($preview_ms / 2000));
        psrpt_rooms_answer(429, ['ok' => false, 'error' => 'one picture at a time', 'code' => 'rate_limited', 'poll' => $poll, 'preview' => $preview_ms]);
    }
    $encoded = $_POST['image'] ?? '';
    if (!is_string($encoded) || strlen($encoded) > (int) ceil($preview_max * 4 / 3) + 4
        || !preg_match('/^[A-Za-z0-9_-]+$/', $encoded)) {
        psrpt_rooms_answer(400, ['ok' => false, 'error' => 'malformed picture']);
    }
    $data = base64_decode(strtr($encoded, '-_', '+/'), true);
    if (!psrpt_rooms_jpeg($data, $preview_max, 640, 360)) {
        psrpt_rooms_answer(400, ['ok' => false, 'error' => 'malformed picture']);
    }
    $temp = $picture . '.' . bin2hex(random_bytes(4)) . '.tmp';
    if (@file_put_contents($temp, $data) === false || !@rename($temp, $picture)) {
        @unlink($temp);
        psrpt_rooms_answer(503, ['ok' => false, 'error' => 'the list cannot keep the picture']);
    }
    psrpt_rooms_answer(200, ['ok' => true, 'poll' => $poll, 'preview' => $preview_ms]);
}

$title = psrpt_rooms_text($_POST['title'] ?? null, 60);
$lang = $_POST['lang'] ?? '';
$game = psrpt_rooms_text($_POST['game'] ?? '', 80);
$host = psrpt_rooms_text($_POST['host'] ?? null, 32);
$players = psrpt_rooms_int($_POST['players'] ?? null, 1, PSRPT_ROOMS_MAX_PLAYERS);
$max = psrpt_rooms_int($_POST['max'] ?? null, 2, PSRPT_ROOMS_MAX_PLAYERS);
$policy = $_POST['policy'] ?? '';
$control = $_POST['control'] ?? 'all';
$web = $_POST['web'] ?? '0';
$invite = $_POST['invite'] ?? '';
$proto = psrpt_rooms_int($_POST['proto'] ?? null, 1, 255);
$title_id = $_POST['title_id'] ?? '';
$console = $_POST['console'] ?? '';
// A game computer: counted apart in the day's numbers (its console says pc or xbox)
$gc = $_POST['gc'] ?? '0';
$cover = $_POST['cover'] ?? '';
// Who plays, as initials only: never names
$initials = $_POST['initials'] ?? '';
// The Twitch channels the players stream on right now, if they want them shown: only logins
$twitch = $_POST['twitch'] ?? '';
$twitch = is_string($twitch) ? strtolower($twitch) : $twitch;
if ($title === null || $title === '' || $host === null || $host === '' || $game === null
    || !is_string($lang) || !preg_match('/^([a-z]{2})?$/', $lang)
    || $players === null || $max === null || $players > $max || $proto === null
    || !in_array($policy, ['ask', 'watch', 'open'], true)
    || !in_array($control, ['all', 'turns', 'host', 'each'], true)
    || !in_array($console, ['', 'ps5', 'ps4', 'pc', 'xbox'], true)
    || ($gc !== '0' && $gc !== '1')
    || ($web !== '0' && $web !== '1')
    || !is_string($title_id) || !preg_match('/^([A-Z]{4}[0-9]{5})?$/', $title_id)
    || !is_string($cover) || !preg_match('/^(https:\/\/image\.api\.playstation\.com\/[A-Za-z0-9._~\/%-]{1,300})?$/', $cover)
    || !is_string($initials) || !preg_match('/^[\p{L}\p{N}?]{0,' . PSRPT_ROOMS_MAX_PLAYERS . '}$/u', $initials) || mb_strlen($initials, 'UTF-8') > $players
    || !is_string($twitch) || !preg_match('/^([a-z0-9_]{3,25}(,[a-z0-9_]{3,25}){0,' . (PSRPT_ROOMS_MAX_PLAYERS - 1) . '})?$/', $twitch)
    // No address in a listed invite: the host is found through the meeting point
    || !is_string($invite) || !preg_match('/^psrpt:\/\/-\/[A-Za-z0-9_-]{22}(\?meet=[A-Za-z0-9._~:\/%-]{1,200})?$/', $invite)) {
    psrpt_rooms_answer(400, ['ok' => false, 'error' => 'malformed room']);
}
// A supporter's room, when its host sent a key that is valid now. A missing, damaged, forged,
// withdrawn or expired one lists the room as before. Checked again with every announcement.
$supporter_key = $_POST['supporter'] ?? '';
$supporter = is_string($supporter_key) && $supporter_key !== '' && is_array(psrpt_rooms_supporter($supporter_key));
// The host's controller: one that does not hold lists the room without it
$pad = psrpt_rooms_pad($_POST['pad'] ?? '', $id, $supporter, $_POST['pad_proof'] ?? '', $_POST['pad_sig'] ?? '');

$per_address = psrpt_rooms_per_address();
$by = $existing !== null ? (string) ($existing['by'] ?? '') : ($per_address > 0 ? psrpt_rooms_announcer($dir) : '');
if ($existing === null) {
    $count = 0;
    foreach (new FilesystemIterator($dir, FilesystemIterator::SKIP_DOTS) as $file) {
        $count += $file->isFile() && $file->getExtension() === 'room' ? 1 : 0;
    }
    if ($count >= $max_rooms) {
        $count = count(psrpt_rooms_read($dir, $ttl)); // takes away what is old
        if ($count >= $max_rooms) {
            header('Retry-After: 60');
            psrpt_rooms_answer(503, ['ok' => false, 'error' => 'the list is full, try again in a minute']);
        }
    }
    // One address does not fill the list
    if ($per_address > 0) {
        $mine = 0;
        foreach (psrpt_rooms_read($dir, $ttl) as $listed) {
            $mine += ($listed['by'] ?? '') === $by ? 1 : 0;
        }
        if ($mine >= $per_address) {
            header('Retry-After: 60');
            psrpt_rooms_answer(429, ['ok' => false, 'error' => 'too many rooms from one address', 'code' => 'rate_limited', 'poll' => $poll, 'preview' => $preview_ms]);
        }
    }
}

$room = [
    'id' => $id,
    'token' => $token_hash,
    'title' => $title,
    'lang' => $lang,
    'game' => $game,
    'host' => $host,
    'players' => $players,
    'max' => $max,
    'policy' => $policy,
    'control' => $control,
    'web' => $web === '1',
    'invite' => $invite,
    'proto' => $proto,
    'title_id' => $title_id,
    'console' => $console,
    'cover' => $cover,
    'initials' => $initials,
    'twitch' => $twitch === '' ? [] : array_values(array_unique(explode(',', $twitch))),
    // Only the mark: never the key or its id
    'supporter' => $supporter,
    // Never the proof or the signature
    'pad' => $pad,
    'created' => $existing !== null ? (int) $existing['created'] : time(),
    't' => time(),
];
if ($by !== '') {
    $room['by'] = $by;
}
$temp = $path . '.' . bin2hex(random_bytes(4)) . '.tmp';
if (@file_put_contents($temp, json_encode($room, JSON_UNESCAPED_UNICODE | JSON_UNESCAPED_SLASHES)) === false || !@rename($temp, $path)) {
    @unlink($temp);
    psrpt_rooms_answer(503, ['ok' => false, 'error' => 'the list cannot keep the room']);
}
// The day's count: a room that is new on the list, or more players than before (the most at once
// can only grow then)
$stats = ($existing === null || $players > (int) ($existing['players'] ?? 0)) ? psrpt_rooms_stats_dir() : null;
if ($stats !== null) {
    $now_listed = psrpt_rooms_now($dir, $ttl);
    $add = [];
    if ($existing === null) {
        $add = ['rooms' => 1, 'supporter_rooms' => $supporter ? 1 : 0, 'on_' . ($console === '' ? 'unknown' : $console) => 1,
            'on_gc' => $gc === '1' && ($console === 'pc' || $console === 'xbox') ? 1 : 0];
    }
    psrpt_rooms_count($stats, $add, ['peak_rooms' => $now_listed['rooms'], 'peak_players' => $now_listed['players']]);
}
psrpt_rooms_answer(200, ['ok' => true, 'poll' => $poll, 'preview' => $preview_ms]);
