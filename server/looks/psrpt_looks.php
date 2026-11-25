<?php
// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// PSRemotePlayTogether looks and supporter keys for supporters and buyers.
//
// The project's own looks for the stream scenes (docs/stream-scenes.md, a .psrptpack file each)
// go to their owners through the app: it lists the looks released so far, shows their previews,
// and fetches a pack with the supporter key (docs/supporters.md), or for a look bought on Ko-fi as
// the installation that redeemed the buyer's code. A new look is released on a date of its own,
// so that a new one comes every week. Everybody may see the list and the previews; a pack is
// handed out only for a supporter key that is valid now, checked with the project's public key
// alone, or to an installation that redeemed a code for that look.
//
// A code can also carry a membership on Ko-fi: then it hands the installation a supporter key
// from a pool that the project signed ahead (supporter-keys pool; the private key is never here),
// and the app asks for the next one by itself while the membership runs. This file keeps no IP
// addresses, no e-mail addresses and no log.
//
// One file, no dependencies but PHP's sodium (PHP 7.4 or newer). README.md next to it says
// how to install it. The project: https://github.com/Crypto90/PSRemotePlayTogether
//
// The looks folder (PSRPT_LOOKS_DIR) holds, next to each other:
//     looks.json         {"looks":[{"id":"neon-night","name":"Neon Night","version":1,"from":"2026-12-01","kofi":"70827d3b8c"}, ...]}
//                        ("from": the day, UTC, from which it is handed out; left out: at once.
//                         "kofi": the code of its item in the Ko-fi shop, ko-fi.com/s/<code>)
//     <id>.psrptpack     the pack
//     <id>.jpg           its preview (640 x 360), optional
// The codes folder (PSRPT_LOOKS_CODES_DIR; unless set, "codes" in the looks folder) holds what
// was bought on Ko-fi. None of it can be made again: keep the folder, and back it up.
//     <sha256 of the code>.json      {"v":1,"looks":["neon-night"],"order":"<sha256 of the order id>","created":<Unix time>,
//                                     "owners":["<sha256 of an owner token>", ...],"member":"<a membership's name>"}
//     owners/<sha256 of a token>.json  {"codes":["<sha256 of a code>", ...]}
//     members/<name>.json             a membership: {"v":1,"tier":"Venue","want":4,"until":<paid until, Unix time>,
//                                     "name":"<a keyed hash of the Ko-fi name>","created":..,"period":<days the last payment was for>,
//                                     "places":[{"id":"<supporter id>","until":<Unix time>,"owners":["<sha256 of a token>"]}]}
//                                     (<name>: a keyed hash of the buyer's e-mail address, made by the shop's webhook)
//     pool.txt                        the keys signed ahead (PSRPT_SUPPORTER_POOL): "<id> <YYYY-MM> <expiry> <key>" a line;
//                                     a new one is put in place with psrpt_looks_pool_install() (the website's admin
//                                     panel), which takes it only when every key is the project's and nothing of the
//                                     old one is lost - or copied over it by hand, unchecked
//     pool-used.txt                   every pool id ever given to a membership, one a line: an id is never given twice
// Deleting a code's file withdraws the code.
// The looks folder also gets counts/<YYYY-MM-DD>/<sha256> (a key's or an installation's packs that day, for the
// day's limit) and counts/days.txt, each cleared day's sums for two years: "<day> <packs> <keys and
// installations> <those at the limit>" a line, no key, id or hash. Next to the file of withdrawn ids
// (PSRPT_SUPPORTER_REVOKED), "<that file>.dates" notes the day each id was added: "<id> <YYYY-MM-DD>" a line.
//
// Reading (GET):
//     ?v=1                 the released looks: {"v":1,"ok":true,"looks":[{"id","name","version","size","from","preview","kofi"}]}
//     ?v=1&preview=<id>    a released look's preview, image/jpeg
// The app (POST, form fields):
//     v=1 action=get id=<id> key=<supporter key>
//     v=1 action=get id=<id> owner=<owner token>      (a look that a code redeemed there covers)
//   answer: the pack itself (application/octet-stream), or {"v":1,"ok":false,"error":"..."}
//   (429 once the key or the installation fetched PSRPT_LOOKS_PER_KEY_DAY packs today, UTC)
//     v=1 action=redeem code=<XXXX-XXXX-XXXX-XXXX> owner=<owner token>
//   answer: {"v":1,"ok":true,"looks":["neon-night", ...]} with the looks the code covers, and for a
//           code with a membership "member" ("active", "ended", "waiting" or "full") and while it is
//           active "key" (a supporter key) and "until" (paid until, Unix time); or an error
//   (403 once PSRPT_LOOKS_OWNERS_PER_CODE other installations redeemed it; a membership of more
//    places takes one installation for each)
//     v=1 action=renew owner=<owner token>
//   answer: {"v":1,"ok":true,"member":"active","key":"psrpt-s1...","until":<Unix time>}, or "member"
//           "ended" (the app keeps its key until it runs out) or "waiting"; 404 with no membership
// An owner token is 32 random bytes in base64url that an installation of the app makes once.
//
// A membership's key: of the pool's keys for the installation's id, the one that runs out first but
// not before the paid time. One place of one id takes up to PSRPT_LOOKS_OWNERS_PER_CODE
// installations; a membership of more places (a venue: one for each console) one installation each.
//
// Each pack handed out carries whom it was fetched for ("licensee", the first field of its JSON):
// the supporter key's id, or "o-" and 16 hex digits of a hash of the order behind the code. A pack
// that turns up in public names the key to withdraw, or the order. Kept per key or installation
// and day is only a count, under a hash, for the day's limit (and each day's sums, above); per code
// and membership only what is shown above, and a membership until 90 days after its paid time.
// The withdrawn ids are changed in one place (psrpt_looks_revoked_change()): under a lock, a whole new
// file moved into place, so that the servers reading it never see half of it.
// An id is 1 to 40 of a-z, 0-9 and "-", starting with a letter or digit.
//
// For whoever runs it, on the command line (as the web server's user):
//     php psrpt_looks.php issue <order> <id> [<id> ...]    a new code for these looks, printed (for a
//                                                          buyer whose e-mail got lost: <order> is the
//                                                          Ko-fi transaction id)
//     php psrpt_looks.php find <o-... | order>             the codes behind a stamp or an order
//     php psrpt_looks.php pool                             how many ids are left, and how far the keys reach
//     php psrpt_looks.php pool skip <n>                    after a restore: the next n ids are never given
//     php psrpt_looks.php member <supporter id>            the membership that has this id
//     php psrpt_looks.php revoke <supporter id>            ends that membership and withdraws its ids

declare(strict_types=1);

// ------------------------------------------------------------------ settings
//
// Each one can also be set as an environment variable of the same name, or in a file
// psrpt_looks.config.php next to this one that returns them as an array (an environment
// variable wins over the file, the file over the value here).

/** Folder with looks.json, the packs and the previews. Must not be reachable from the web. */
const PSRPT_LOOKS_DIR = '';
/** The project's public key for supporter keys (base64url, 32 bytes). Empty: no pack for anybody. */
const PSRPT_SUPPORTER_PUBKEY = '';
/** A file with withdrawn supporter ids, one per line. Empty: none. */
const PSRPT_SUPPORTER_REVOKED = '';
/** Packs one supporter key, or one installation with codes, may fetch per day (UTC): all looks twice over, then 429. */
const PSRPT_LOOKS_PER_KEY_DAY = 60;
/** Folder for the codes of looks bought on Ko-fi; keep it and back it up. Empty: "codes" in the looks folder. Must not be reachable from the web. */
const PSRPT_LOOKS_CODES_DIR = '';
/** Installations one code may be redeemed on: the buyer's own computers. */
const PSRPT_LOOKS_OWNERS_PER_CODE = 3;
/** The supporter keys signed ahead for memberships (supporter-keys pool); private, backed up. Empty: "pool.txt" in the codes folder. */
const PSRPT_SUPPORTER_POOL = '';

function psrpt_looks_config(): array
{
    static $config = null;
    if ($config === null) {
        $file = __DIR__ . DIRECTORY_SEPARATOR . 'psrpt_looks.config.php';
        $read = is_file($file) ? include $file : [];
        $config = is_array($read) ? $read : [];
    }
    return $config;
}

function psrpt_looks_setting(string $name, string $default): string
{
    $value = getenv($name);
    if ($value === false || $value === '') {
        $config = psrpt_looks_config();
        $value = isset($config[$name]) && is_scalar($config[$name]) ? (string) $config[$name] : '';
    }
    return $value === '' ? $default : $value;
}

/** @return never */
function psrpt_looks_answer(int $status, array $body): void
{
    http_response_code($status);
    header('Content-Type: application/json; charset=utf-8');
    header('Cache-Control: no-store');
    header('X-Content-Type-Options: nosniff');
    header('X-Robots-Tag: noindex, nofollow');
    echo json_encode(['v' => 1] + $body, JSON_UNESCAPED_UNICODE | JSON_UNESCAPED_SLASHES);
    exit;
}

function psrpt_looks_b64($text): ?string
{
    if (!is_string($text) || $text === '' || !preg_match('/^[A-Za-z0-9_-]+$/', $text)) {
        return null;
    }
    $raw = base64_decode(strtr($text, '-_', '+/') . str_repeat('=', (4 - strlen($text) % 4) % 4), true);
    return $raw === false ? null : $raw;
}

/**
 * A supporter key's id and expiry when the project signed it - its shape and its signature, whatever
 * its expiry or the list of withdrawn ids say; a string saying why not otherwise.
 *
 * @return array{id: string, exp: int}|string
 */
function psrpt_looks_signed($key)
{
    if (!function_exists('sodium_crypto_sign_verify_detached')) {
        return 'this server cannot check supporter keys (PHP without sodium)';
    }
    $pub = psrpt_looks_b64(psrpt_looks_setting('PSRPT_SUPPORTER_PUBKEY', PSRPT_SUPPORTER_PUBKEY));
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
    $payload = psrpt_looks_b64($parts[0]);
    $sig = psrpt_looks_b64($parts[1]);
    if ($payload === null || $sig === null || strlen($sig) !== SODIUM_CRYPTO_SIGN_BYTES
        || !preg_match('/^\{"v":1,"id":"([0-9a-f]{16})","exp":([1-9][0-9]{0,11})\}$/', $payload, $m)) {
        return 'this is not a supporter key';
    }
    if (!sodium_crypto_sign_verify_detached($sig, $payload, $pub)) {
        return 'this key was not made by the project';
    }
    return ['id' => $m[1], 'exp' => (int) $m[2]];
}

/**
 * A supporter key's id and expiry when it is valid now; a string saying why not otherwise.
 * Exactly what coplay's CheckSupporterKey() takes (supporter.h), as psrpt_links.php checks it.
 *
 * @return array{id: string, exp: int}|string
 */
function psrpt_looks_supporter($key)
{
    $signed = psrpt_looks_signed($key);
    if (is_string($signed)) {
        return $signed;
    }
    $revoked_file = psrpt_looks_setting('PSRPT_SUPPORTER_REVOKED', PSRPT_SUPPORTER_REVOKED);
    if ($revoked_file !== '' && is_file($revoked_file)) {
        $revoked = file($revoked_file, FILE_IGNORE_NEW_LINES | FILE_SKIP_EMPTY_LINES) ?: [];
        if (in_array($signed['id'], array_map('trim', $revoked), true)) {
            return 'this key was withdrawn';
        }
    }
    if ($signed['exp'] <= time()) {
        return 'this key has run out';
    }
    return $signed;
}

function psrpt_looks_id($value): ?string
{
    return is_string($value) && preg_match('/^[a-z0-9][a-z0-9-]{0,39}$/', $value) ? $value : null;
}

/**
 * Every look of looks.json with a well-formed id and day, released or not, with or without its pack:
 * "kofi" is the code of its item in the Ko-fi shop, or "".
 *
 * @return array<string, array{id: string, name: string, version: int, from: string, kofi: string}>
 */
function psrpt_looks_list(string $dir): array
{
    $raw = @file_get_contents($dir . DIRECTORY_SEPARATOR . 'looks.json');
    $data = is_string($raw) ? json_decode($raw, true) : null;
    $list = is_array($data) && isset($data['looks']) && is_array($data['looks']) ? $data['looks'] : [];
    $looks = [];
    foreach ($list as $look) {
        if (!is_array($look)) {
            continue;
        }
        $id = psrpt_looks_id($look['id'] ?? null);
        $from = is_string($look['from'] ?? null) ? $look['from'] : '';
        if ($id === null || ($from !== '' && !preg_match('/^\d{4}-\d{2}-\d{2}$/', $from))) {
            continue;
        }
        $name = is_string($look['name'] ?? null) ? trim($look['name']) : $id;
        $name = function_exists('mb_substr') ? mb_substr($name, 0, 60) : substr($name, 0, 60);
        $kofi = $look['kofi'] ?? null;
        $looks[$id] = [
            'id' => $id,
            'name' => $name !== '' ? $name : $id,
            'version' => max(1, (int) ($look['version'] ?? 1)),
            'from' => $from,
            'kofi' => is_string($kofi) && preg_match('/^[a-z0-9]{1,40}$/i', $kofi) ? strtolower($kofi) : '',
        ];
    }
    return $looks;
}

/**
 * The looks released by now, from looks.json, each with its pack in the folder.
 *
 * @return array<string, array{id: string, name: string, version: int, from: string, size: int, preview: bool, kofi?: string}>
 */
function psrpt_looks_released(string $dir): array
{
    $today = gmdate('Y-m-d');
    $released = [];
    foreach (psrpt_looks_list($dir) as $id => $look) {
        // basename(): an id never names another folder
        $pack = $dir . DIRECTORY_SEPARATOR . basename($id) . '.psrptpack';
        if ($look['from'] > $today || !is_file($pack)) {
            continue;
        }
        $released[$id] = [
            'id' => $id,
            'name' => $look['name'],
            'version' => $look['version'],
            'from' => $look['from'],
            'size' => (int) filesize($pack),
            'preview' => is_file($dir . DIRECTORY_SEPARATOR . basename($id) . '.jpg'),
        ] + ($look['kofi'] !== '' ? ['kofi' => $look['kofi']] : []);
    }
    return $released;
}

/** Puts "Require all denied" into a folder, should it end up under the web root after all. */
function psrpt_looks_deny(string $dir): void
{
    $deny = $dir . DIRECTORY_SEPARATOR . '.htaccess';
    if (!is_file($deny) && is_writable($dir)) {
        @file_put_contents($deny, "Require all denied\n");
    }
}

/** The codes folder: PSRPT_LOOKS_CODES_DIR, or "codes" in the looks folder. */
function psrpt_looks_codes_dir(string $dir): string
{
    $codes = psrpt_looks_setting('PSRPT_LOOKS_CODES_DIR', PSRPT_LOOKS_CODES_DIR);
    return $codes !== '' ? $codes : $dir . DIRECTORY_SEPARATOR . 'codes';
}

/**
 * A code as somebody typed it (any case, with or without dashes and spaces) in its one form
 * XXXX-XXXX-XXXX-XXXX, or null. Its 32 letters leave out 0, 1, I and O, which are easily mixed up.
 */
function psrpt_looks_code($text): ?string
{
    if (!is_string($text) || strlen($text) > 64) {
        return null;
    }
    $plain = strtoupper((string) preg_replace('/[\s-]+/', '', $text));
    return preg_match('/^[2-9A-HJ-NP-Z]{16}$/', $plain) ? implode('-', str_split($plain, 4)) : null;
}

/** Where a code is kept: under a hash of it, never the code itself. */
function psrpt_looks_code_file(string $codes, string $code): string
{
    return $codes . DIRECTORY_SEPARATOR . hash('sha256', $code) . '.json';
}

/** What a pack fetched with a code names: "o-" and 16 hex digits of a hash of its order's hash. */
function psrpt_looks_stamp(string $order_hash): string
{
    return 'o-' . substr(hash('sha256', $order_hash), 0, 16);
}

/**
 * A new code for these looks, bought with this order (a Ko-fi transaction id, kept only as its
 * hash), and for a membership ($member: its name, psrpt_looks_member_pay()) when given: 16 of the
 * 32 letters, 80 bits from the system's random source. Gives the code, or null when it could not
 * be stored.
 */
function psrpt_looks_code_create(string $codes, array $looks, string $order, string $member = ''): ?string
{
    if (!is_dir($codes) && !@mkdir($codes, 0700, true) && !is_dir($codes)) {
        return null;
    }
    psrpt_looks_deny($codes);
    $record = (string) json_encode(['v' => 1, 'looks' => array_values($looks), 'order' => hash('sha256', $order),
        'created' => time(), 'owners' => []] + (preg_match('/^[0-9a-f]{64}$/', $member) ? ['member' => $member] : []), JSON_UNESCAPED_SLASHES);
    $letters = '23456789ABCDEFGHJKLMNPQRSTUVWXYZ';
    for ($try = 0; $try < 3; $try++) {
        $code = '';
        for ($i = 0; $i < 16; $i++) {
            $code .= ($i > 0 && $i % 4 === 0 ? '-' : '') . $letters[random_int(0, 31)];
        }
        // 'x': never over a code that exists
        $handle = @fopen(psrpt_looks_code_file($codes, $code), 'x');
        if ($handle === false) {
            continue;
        }
        $written = fwrite($handle, $record) === strlen($record) && fflush($handle);
        fclose($handle);
        if ($written) {
            return $code;
        }
        @unlink(psrpt_looks_code_file($codes, $code));
        return null;
    }
    return null;
}

/** An owner token (32 random bytes in base64url, made once by an installation of the app) as its hash, or null. */
function psrpt_looks_owner($text): ?string
{
    $raw = is_string($text) && strlen($text) === 43 ? psrpt_looks_b64($text) : null;
    return $raw !== null && strlen($raw) === 32 ? hash('sha256', (string) $text) : null;
}

/**
 * The JSON object in a file opened for reading and writing, locked until psrpt_looks_unlock().
 * Null and nothing kept open when the file is not there (unless $create) or cannot be locked.
 *
 * @return array{0: resource, 1: array<string, mixed>}|null
 */
function psrpt_looks_lock(string $file, bool $create): ?array
{
    $handle = @fopen($file, $create ? 'c+' : 'r+');
    if ($handle === false) {
        return null;
    }
    if (!flock($handle, LOCK_EX)) {
        fclose($handle);
        return null;
    }
    $data = json_decode((string) stream_get_contents($handle), true);
    return [$handle, is_array($data) ? $data : []];
}

/** Writes $data into a file psrpt_looks_lock() opened, when given, and closes it. */
function psrpt_looks_unlock($handle, ?array $data = null): bool
{
    $ok = true;
    if ($data !== null) {
        $text = (string) json_encode($data, JSON_UNESCAPED_SLASHES);
        $ok = ftruncate($handle, 0) && rewind($handle) && fwrite($handle, $text) === strlen($text) && fflush($handle);
    }
    flock($handle, LOCK_UN);
    fclose($handle);
    return $ok;
}

/** Puts $text in place of a file at once: a new file moved over it, so that whoever reads it never sees half of it. */
function psrpt_looks_replace(string $file, string $text): bool
{
    $tmp = $file . '.' . bin2hex(random_bytes(4)) . '.tmp';
    if (@file_put_contents($tmp, $text) !== strlen($text) || !@rename($tmp, $file)) {
        @unlink($tmp);
        return false;
    }
    return true;
}

/**
 * Whom a pack of this look is for when an installation asks for it with its owner token: the
 * stamp of the first code it redeemed that covers the look and is not withdrawn, or null.
 */
function psrpt_looks_covered(string $codes, string $owner, string $id): ?string
{
    $index = json_decode((string) @file_get_contents($codes . DIRECTORY_SEPARATOR . 'owners' . DIRECTORY_SEPARATOR . $owner . '.json'), true);
    foreach (is_array($index) && is_array($index['codes'] ?? null) ? $index['codes'] : [] as $code_hash) {
        if (!is_string($code_hash) || !preg_match('/^[0-9a-f]{64}$/', $code_hash)) {
            continue;
        }
        $record = json_decode((string) @file_get_contents($codes . DIRECTORY_SEPARATOR . $code_hash . '.json'), true);
        if (is_array($record) && is_array($record['looks'] ?? null) && is_array($record['owners'] ?? null)
            && is_string($record['order'] ?? null) && in_array($id, $record['looks'], true) && in_array($owner, $record['owners'], true)) {
            return psrpt_looks_stamp($record['order']);
        }
    }
    return null;
}

// ------------------------------------------------------------------ memberships

/** The pool of keys signed ahead: PSRPT_SUPPORTER_POOL, or pool.txt in the codes folder. */
function psrpt_looks_pool_file(string $codes): string
{
    $pool = psrpt_looks_setting('PSRPT_SUPPORTER_POOL', PSRPT_SUPPORTER_POOL);
    return $pool !== '' ? $pool : $codes . DIRECTORY_SEPARATOR . 'pool.txt';
}

/**
 * A line of the pool as supporter-keys pool writes it, "<id> <YYYY-MM> <expiry> <key>": [id, month,
 * expiry, key], or null for a line of another shape (a comment, an empty line).
 *
 * @return array{0: string, 1: string, 2: int, 3: string}|null
 */
function psrpt_looks_pool_line(string $line): ?array
{
    return preg_match('/^([0-9a-f]{16}) (\d{4}-\d{2}) ([1-9][0-9]{0,11}) (psrpt-s1\.[A-Za-z0-9_-]{20,120}\.[A-Za-z0-9_-]{80,90})\s*$/', $line, $m)
        ? [$m[1], $m[2], (int) $m[3], $m[4]] : null;
}

/**
 * The supporter keys signed ahead (coplay/tools/supporter-keys.cpp, "pool"): for each id, in the
 * file's order, its keys as [expiry, key, month], the one that runs out first first. Lines of
 * another shape are left out.
 *
 * @return array<string, list<array{0: int, 1: string, 2: string}>>
 */
function psrpt_looks_pool(string $codes): array
{
    $pool = [];
    $handle = @fopen(psrpt_looks_pool_file($codes), 'rb');
    if ($handle === false) {
        return [];
    }
    while (($text = fgets($handle)) !== false) {
        $line = psrpt_looks_pool_line($text);
        if ($line !== null) {
            $pool[$line[0]][] = [$line[2], $line[3], $line[1]];
        }
    }
    fclose($handle);
    foreach ($pool as $id => $keys) {
        usort($keys, fn ($a, $b) => $a[0] <=> $b[0]);
        $pool[$id] = $keys;
    }
    return $pool;
}

/** Every pool id ever given to a membership (pool-used.txt): never given again. @return array<string, true> */
function psrpt_looks_pool_used(string $codes): array
{
    $used = [];
    foreach (@file($codes . DIRECTORY_SEPARATOR . 'pool-used.txt', FILE_IGNORE_NEW_LINES | FILE_SKIP_EMPTY_LINES) ?: [] as $line) {
        if (preg_match('/^[0-9a-f]{16}$/', trim($line))) {
            $used[trim($line)] = true;
        }
    }
    return $used;
}

/**
 * An id's key for a time paid until $until: the one that runs out first but not before it, or
 * when the pool does not reach that far its last one ("short"). Null when the pool has none.
 *
 * @return array{key: string, exp: int, short: bool}|null
 */
function psrpt_looks_pool_key(array $pool, string $id, int $until): ?array
{
    $keys = $pool[$id] ?? [];
    foreach ($keys as [$exp, $key]) {
        if ($exp >= $until) {
            return ['key' => $key, 'exp' => $exp, 'short' => false];
        }
    }
    return $keys ? ['key' => $keys[count($keys) - 1][1], 'exp' => $keys[count($keys) - 1][0], 'short' => true] : null;
}

/** Where a membership is kept: its name is a keyed hash the shop's webhook makes, 64 hex digits. */
function psrpt_looks_member_file(string $codes, string $member): ?string
{
    return preg_match('/^[0-9a-f]{64}$/', $member) ? $codes . DIRECTORY_SEPARATOR . 'members' . DIRECTORY_SEPARATOR . $member . '.json' : null;
}

/**
 * The lock for every change to the memberships, the pool's ids and their installations: one at a
 * time. Null when it cannot be had.
 *
 * @return resource|null
 */
function psrpt_looks_members_lock(string $codes)
{
    $dir = $codes . DIRECTORY_SEPARATOR . 'members';
    if (!is_dir($dir) && !@mkdir($dir, 0700, true) && !is_dir($dir)) {
        return null;
    }
    psrpt_looks_deny($codes);
    $lock = @fopen($dir . DIRECTORY_SEPARATOR . 'lock', 'c');
    if ($lock === false) {
        return null;
    }
    if (!flock($lock, LOCK_EX)) {
        fclose($lock);
        return null;
    }
    return $lock;
}

/** A membership as stored, made whole, or null when there is none. */
function psrpt_looks_member_read(string $codes, string $member): ?array
{
    $file = psrpt_looks_member_file($codes, $member);
    $record = $file === null ? null : json_decode((string) @file_get_contents($file), true);
    if (!is_array($record) || !is_array($record['places'] ?? null)) {
        return null;
    }
    $places = [];
    foreach ($record['places'] as $place) {
        if (is_array($place)) {
            $places[] = ['id' => is_string($place['id'] ?? null) && preg_match('/^[0-9a-f]{16}$/', $place['id']) ? $place['id'] : '',
                'until' => (int) ($place['until'] ?? 0),
                'owners' => array_values(array_filter(is_array($place['owners'] ?? null) ? $place['owners'] : [], 'is_string'))];
        }
    }
    return ['v' => 1, 'tier' => is_string($record['tier'] ?? null) ? $record['tier'] : '', 'want' => max(1, (int) ($record['want'] ?? 1)),
        'until' => (int) ($record['until'] ?? 0), 'name' => is_string($record['name'] ?? null) ? $record['name'] : '',
        'created' => (int) ($record['created'] ?? 0), 'period' => max(0, (int) ($record['period'] ?? 0)), 'places' => $places];
}

/** Stores a membership: a whole new file in place of the old one. */
function psrpt_looks_member_write(string $codes, string $member, array $record): bool
{
    $file = psrpt_looks_member_file($codes, $member);
    if ($file === null) {
        return false;
    }
    $text = (string) json_encode($record, JSON_UNESCAPED_SLASHES);
    $tmp = $file . '.' . bin2hex(random_bytes(4)) . '.tmp';
    if (@file_put_contents($tmp, $text) !== strlen($text) || !@rename($tmp, $file)) {
        @unlink($tmp);
        return false;
    }
    return true;
}

/**
 * Brings a membership's places in line with what it pays for: the places beyond its number go once
 * their own paid time ran out (a lower tier keeps the old ones until then), missing places are
 * added, and places without an id get pool ids that were never given before. Call it under the
 * members' lock. Gives how many places still wait for an id (the pool has none left).
 */
function psrpt_looks_member_fill(string $codes, array &$record, int $now): int
{
    $places = [];
    foreach ($record['places'] as $i => $place) {
        if ($i < $record['want'] || $place['until'] >= $now) {
            $places[] = $place;
        }
    }
    while (count($places) < $record['want']) {
        $places[] = ['id' => '', 'until' => $record['until'], 'owners' => []];
    }
    $missing = count(array_filter($places, fn ($p) => $p['id'] === ''));
    if ($missing > 0) {
        $used = psrpt_looks_pool_used($codes);
        $free = array_values(array_filter(array_keys(psrpt_looks_pool($codes)), fn ($id) => !isset($used[$id])));
        $given = [];
        foreach ($places as $i => $place) {
            if ($place['id'] === '' && $free) {
                $places[$i]['id'] = (string) array_shift($free);
                $given[] = $places[$i]['id'];
            }
        }
        if ($given && @file_put_contents($codes . DIRECTORY_SEPARATOR . 'pool-used.txt', implode("\n", $given) . "\n", FILE_APPEND) === false) {
            foreach ($places as $i => $place) {
                if (in_array($place['id'], $given, true)) {
                    $places[$i]['id'] = '';
                }
            }
        }
        $missing = count(array_filter($places, fn ($p) => $p['id'] === ''));
    }
    $record['places'] = $places;
    return $missing;
}

/**
 * A payment for a membership (the shop's webhook): $want places (0: as many as it has now, at least
 * one) for $days more, counted from its paid time or from now, whichever is later. Makes the
 * membership when there is none: $member is a keyed hash of the buyer's e-mail address, $name one of
 * the Ko-fi name (for the operator's lookups). The membership notes how many days this payment was
 * for ("period": 365 or more, a year paid at once). Gives ['new' => bool, 'record' => the membership,
 * 'waiting' => places still without an id], or null when it could not be stored.
 */
function psrpt_looks_member_pay(string $codes, string $member, string $name, string $tier, int $want, int $days, int $now): ?array
{
    if (psrpt_looks_member_file($codes, $member) === null || $days < 1) {
        return null;
    }
    $lock = psrpt_looks_members_lock($codes);
    if ($lock === null) {
        return null;
    }
    try {
        $record = psrpt_looks_member_read($codes, $member);
        $new = $record === null;
        if ($record === null) {
            $record = ['v' => 1, 'tier' => $tier, 'want' => max(1, $want), 'until' => 0, 'name' => $name, 'created' => $now, 'period' => 0, 'places' => []];
        }
        $record['period'] = $days;
        if ($want > 0) {
            $record['want'] = min(16, $want);
            $record['tier'] = $tier;
        } elseif ($record['until'] < $now) {
            $record['want'] = 1;
            $record['tier'] = $tier;
        }
        if ($name !== '') {
            $record['name'] = $name;
        }
        $record['until'] = max($record['until'], $now) + $days * 86400;
        foreach ($record['places'] as $i => $place) {
            if ($i < $record['want']) {
                $record['places'][$i]['until'] = $record['until'];
            }
        }
        $waiting = psrpt_looks_member_fill($codes, $record, $now);
        if (!psrpt_looks_member_write($codes, $member, $record)) {
            return null;
        }
        return ['new' => $new, 'record' => $record, 'waiting' => $waiting];
    } finally {
        flock($lock, LOCK_UN);
        fclose($lock);
    }
}

/**
 * An installation's supporter key in a membership. With $bind, an installation that has no place
 * yet gets one where there is room: one place takes up to PSRPT_LOOKS_OWNERS_PER_CODE
 * installations when the membership has one, else one each. Gives ["member" => "active" with "key"
 * and "until", "ended", "waiting" (no id for it yet) or "full" (no room)].
 *
 * @return array{member: string, key?: string, until?: int}
 */
function psrpt_looks_member_key(string $codes, string $member, string $owner, bool $bind, int $now): array
{
    $lock = psrpt_looks_members_lock($codes);
    if ($lock === null) {
        return ['member' => 'waiting'];
    }
    try {
        $record = psrpt_looks_member_read($codes, $member);
        if ($record === null) {
            return ['member' => 'ended'];
        }
        $before = json_encode($record);
        $waiting = psrpt_looks_member_fill($codes, $record, $now);
        $mine = null;
        foreach ($record['places'] as $i => $place) {
            if (in_array($owner, $place['owners'], true)) {
                $mine = $i;
                break;
            }
        }
        if ($mine === null && $bind && $record['until'] >= $now) {
            $room = count($record['places']) === 1
                ? max(1, (int) psrpt_looks_setting('PSRPT_LOOKS_OWNERS_PER_CODE', (string) PSRPT_LOOKS_OWNERS_PER_CODE)) : 1;
            foreach ($record['places'] as $i => $place) {
                if ($place['id'] !== '' && $place['until'] >= $now && count($place['owners']) < $room) {
                    $record['places'][$i]['owners'][] = $owner;
                    $mine = $i;
                    break;
                }
            }
        }
        if (json_encode($record) !== $before) {
            psrpt_looks_member_write($codes, $member, $record);
        }
        if ($mine === null) {
            return ['member' => $record['until'] < $now ? 'ended' : ($waiting > 0 ? 'waiting' : 'full')];
        }
        $place = $record['places'][$mine];
        if ($place['until'] < $now) {
            return ['member' => 'ended'];
        }
        $key = psrpt_looks_pool_key(psrpt_looks_pool($codes), $place['id'], $place['until']);
        if ($key === null || $key['short']) {
            // The operator is told (the shop's webhook, psrpt_looks_pool_state()): the pool must reach further
            @file_put_contents($codes . DIRECTORY_SEPARATOR . 'pool-short', (string) $place['until']);
        }
        return $key === null ? ['member' => 'waiting'] : ['member' => 'active', 'key' => $key['key'], 'until' => $place['until']];
    } finally {
        flock($lock, LOCK_UN);
        fclose($lock);
    }
}

/**
 * The pool at a glance, for the operator and the shop's mail: ids in it, ids never given, the
 * month up to which every id has keys, memberships waiting for an id, and whether a key from the
 * pool's end was handed out (cleared once the pool reaches further again).
 *
 * @return array{ids: int, free: int, last: string, last_exp: int, waiting: int, short: bool}
 */
function psrpt_looks_pool_state(string $codes): array
{
    $pool = psrpt_looks_pool($codes);
    $used = psrpt_looks_pool_used($codes);
    $last = '';
    $last_exp = 0;
    foreach ($pool as $keys) {
        $end = $keys[count($keys) - 1];
        if ($last === '' || $end[0] < $last_exp) {
            [$last_exp, , $last] = $end;
        }
    }
    $waiting = 0;
    foreach (glob($codes . DIRECTORY_SEPARATOR . 'members' . DIRECTORY_SEPARATOR . '*.json') ?: [] as $file) {
        $record = psrpt_looks_member_read($codes, basename($file, '.json'));
        foreach ($record['places'] ?? [] as $place) {
            $waiting += $place['id'] === '' ? 1 : 0;
        }
    }
    $short_file = $codes . DIRECTORY_SEPARATOR . 'pool-short';
    $needed = (int) @file_get_contents($short_file);
    if (is_file($short_file) && $last_exp > 0 && $last_exp >= $needed) {
        @unlink($short_file);
    }
    return ['ids' => count($pool), 'free' => count(array_filter(array_keys($pool), fn ($id) => !isset($used[$id]))),
        'last' => $last, 'last_exp' => $last_exp, 'waiting' => $waiting, 'short' => is_file($short_file)];
}

/** When a month's key of the pool runs out: the 8th of the next month, 00:00 UTC (supporter-keys, PoolExpiry()). */
function psrpt_looks_pool_expiry(string $month): int
{
    return gmmktime(0, 0, 0, (int) substr($month, 5, 2) + 1, 8, (int) substr($month, 0, 4));
}

/**
 * A new pool, as supporter-keys pool writes it, checked against the one in place before it may replace
 * it. Every line but comments and empty ones is "<id> <YYYY-MM> <expiry> <key>"; every key is signed with
 * the project's key (PSRPT_SUPPORTER_PUBKEY) for its line's id and expiry, and the expiry is its month's;
 * every id of the pool in place and every id ever given (pool-used.txt) is in it; and no id, nor the pool
 * as a whole, reaches less far than before - the safety net against a new file with other ids. At most
 * 16 MB. Gives ["ok" => true, "ids", "new" (ids not in the pool before), "keys", "last" (the month up to
 * which every id has keys), "last_exp"], or ["ok" => false, "why" => format, signature or lost, "error"]:
 * a line by its number, never its text.
 *
 * @return array{ok: bool, ids?: int, new?: int, keys?: int, last?: string, last_exp?: int, why?: string, error?: string}
 */
function psrpt_looks_pool_check(string $codes, string $text): array
{
    $no = fn (string $why, string $error): array => ['ok' => false, 'why' => $why, 'error' => $error];
    if (strlen($text) > 16 * 1024 * 1024) {
        return $no('format', 'the file is larger than 16 MB');
    }
    $pub = psrpt_looks_b64(psrpt_looks_setting('PSRPT_SUPPORTER_PUBKEY', PSRPT_SUPPORTER_PUBKEY));
    if (!function_exists('sodium_crypto_sign_verify_detached') || $pub === null || strlen($pub) !== SODIUM_CRYPTO_SIGN_PUBLICKEYBYTES) {
        return $no('signature', 'this server has no public key of the project (PSRPT_SUPPORTER_PUBKEY) to check the keys with');
    }
    $ends = [];
    $keys = 0;
    foreach (explode("\n", $text) as $number => $raw) {
        $raw = rtrim($raw, "\r");
        if ($raw === '' || $raw[0] === '#') {
            continue;
        }
        $line = psrpt_looks_pool_line($raw);
        if ($line === null || !preg_match('/^\d{4}-(0[1-9]|1[0-2])$/', $line[1])) {
            return $no('format', 'line ' . ($number + 1) . ' is not "<id> <YYYY-MM> <expiry> <key>" as supporter-keys pool writes it');
        }
        $signed = psrpt_looks_signed($line[3]);
        if (is_string($signed)) {
            $foreign = $signed === 'this key was not made by the project';
            return $no($foreign ? 'signature' : 'format', 'line ' . ($number + 1) . ': ' . $signed . ($foreign ? ' - a file signed with another key pair is refused as a whole' : ''));
        }
        if ($signed['id'] !== $line[0] || $signed['exp'] !== $line[2] || $line[2] !== psrpt_looks_pool_expiry($line[1])) {
            return $no('signature', 'line ' . ($number + 1) . ': the key is not the one for the id, month and expiry the line names');
        }
        $ends[$line[0]] = max($ends[$line[0]] ?? 0, $line[2]);
        $keys++;
    }
    if ($keys === 0) {
        return $no('format', 'the file holds no key');
    }
    $before = psrpt_looks_pool($codes);
    $missing = array_values(array_diff(array_keys($before), array_keys($ends)));
    if ($missing) {
        return $no('lost', count($missing) . ' id(s) of the pool on the server are not in the file, ' . $missing[0] . ' the first: extend the same file '
            . 'every time - a new one holds other ids (lost your copy? download the server\'s first)');
    }
    $given = array_values(array_diff(array_keys(psrpt_looks_pool_used($codes)), array_keys($ends)));
    if ($given) {
        return $no('lost', count($given) . ' id(s) given to memberships are not in the file, ' . $given[0] . ' the first: their supporters would get no more keys');
    }
    foreach ($before as $id => $old) {
        if ($ends[$id] < $old[count($old) - 1][0]) {
            return $no('lost', 'the keys of ' . $id . ' reach only to ' . gmdate('Y-m-d', $ends[$id]) . ', those on the server to '
                . gmdate('Y-m-d', $old[count($old) - 1][0]) . ': the file reaches less far than the pool in place');
        }
    }
    $last_exp = min($ends);
    $state = psrpt_looks_pool_state($codes);
    if ($state['last_exp'] > 0 && $last_exp < $state['last_exp']) {
        return $no('lost', 'every id has keys only up to ' . gmdate('Y-m-d', $last_exp) . ', the pool in place up to ' . gmdate('Y-m-d', $state['last_exp'])
            . ': the file reaches less far');
    }
    return ['ok' => true, 'ids' => count($ends), 'new' => count(array_diff_key($ends, $before)), 'keys' => $keys,
        'last' => gmdate('Y-m', $last_exp - 8 * 86400), 'last_exp' => $last_exp]; // the last day of the month whose key runs out then
}

/**
 * Puts a new pool in place of the one there once psrpt_looks_pool_check() takes it, under the members'
 * lock, so that no id is given while it changes: a file of its own beside it, readable by the server's
 * user alone (0600) before a key is written to it, moved over the old one. Gives the check's answer
 * (["why" => "busy"] when it could not be written).
 *
 * @return array{ok: bool, ids?: int, new?: int, keys?: int, last?: string, last_exp?: int, why?: string, error?: string}
 */
function psrpt_looks_pool_install(string $codes, string $text): array
{
    $lock = psrpt_looks_members_lock($codes);
    if ($lock === null) {
        return ['ok' => false, 'why' => 'busy', 'error' => 'the pool cannot be changed right now, try again'];
    }
    try {
        $checked = psrpt_looks_pool_check($codes, $text);
        if (!$checked['ok']) {
            return $checked;
        }
        $file = psrpt_looks_pool_file($codes);
        $tmp = $file . '.' . bin2hex(random_bytes(4)) . '.tmp';
        $handle = @fopen($tmp, 'x');
        $ok = $handle !== false && @chmod($tmp, 0600) && fwrite($handle, $text) === strlen($text) && fflush($handle);
        if ($handle !== false) {
            fclose($handle);
        }
        if (!$ok || !@rename($tmp, $file)) {
            @unlink($tmp);
            return ['ok' => false, 'why' => 'busy', 'error' => 'the pool could not be written, nothing changed'];
        }
        return $checked;
    } finally {
        flock($lock, LOCK_UN);
        fclose($lock);
    }
}

/** Forgets memberships 90 days after their paid time ran out; their ids are never given again. Gives how many. */
function psrpt_looks_members_sweep(string $codes, int $now): int
{
    $gone = 0;
    foreach (glob($codes . DIRECTORY_SEPARATOR . 'members' . DIRECTORY_SEPARATOR . '*.json') ?: [] as $file) {
        $record = psrpt_looks_member_read($codes, basename($file, '.json'));
        if ($record !== null && $record['until'] + 90 * 86400 < $now && @unlink($file)) {
            $gone++;
        }
    }
    return $gone;
}

/** The membership one of whose places has this supporter id: [its name, the membership], or null. */
function psrpt_looks_member_by_id(string $codes, string $id): ?array
{
    foreach (glob($codes . DIRECTORY_SEPARATOR . 'members' . DIRECTORY_SEPARATOR . '*.json') ?: [] as $file) {
        $record = psrpt_looks_member_read($codes, basename($file, '.json'));
        foreach ($record['places'] ?? [] as $place) {
            if ($place['id'] === $id) {
                return [basename($file, '.json'), $record];
            }
        }
    }
    return null;
}

/**
 * Ends a membership now and withdraws its ids: they go into the file of withdrawn keys
 * (PSRPT_SUPPORTER_REVOKED, psrpt_looks_revoked_change()), which every server of the project reads,
 * and its installations get no key any more. Gives the ids withdrawn, or null.
 *
 * @return list<string>|null
 */
function psrpt_looks_member_revoke(string $codes, string $member, int $now): ?array
{
    $lock = psrpt_looks_members_lock($codes);
    if ($lock === null) {
        return null;
    }
    try {
        $record = psrpt_looks_member_read($codes, $member);
        if ($record === null) {
            return null;
        }
        $ids = array_values(array_filter(array_column($record['places'], 'id')));
        if ($ids && !psrpt_looks_revoked_change(psrpt_looks_setting('PSRPT_SUPPORTER_REVOKED', PSRPT_SUPPORTER_REVOKED), $ids, [], $now)) {
            return null;
        }
        $record['until'] = $now - 1;
        foreach ($record['places'] as $i => $place) {
            $record['places'][$i]['until'] = $now - 1;
            $record['places'][$i]['owners'] = [];
        }
        return psrpt_looks_member_write($codes, $member, $record) ? $ids : null;
    } finally {
        flock($lock, LOCK_UN);
        fclose($lock);
    }
}

/** A membership in words, for the operator. */
function psrpt_looks_member_text(string $member, array $record): string
{
    $text = 'membership ' . substr($member, 0, 12) . '…: ' . ($record['tier'] !== '' ? $record['tier'] : 'no tier') . ', ' . $record['want']
        . ' place(s), paid until ' . gmdate('Y-m-d', $record['until']) . ' UTC' . ($record['until'] < time() ? ' (ended)' : '')
        . ', since ' . gmdate('Y-m-d', $record['created']) . "\n";
    foreach ($record['places'] as $place) {
        $text .= '    ' . ($place['id'] !== '' ? $place['id'] : '(waits for an id)') . ' until ' . gmdate('Y-m-d', $place['until'])
            . ', on ' . count($place['owners']) . " installation(s)\n";
    }
    return $text;
}

// ------------------------------------------------------------------ withdrawn ids

/** The days (UTC) on which psrpt_looks_revoked_change() added ids, from "<file>.dates". @return array<string, string> */
function psrpt_looks_revoked_dates(string $file): array
{
    $dates = [];
    foreach (@file($file . '.dates', FILE_IGNORE_NEW_LINES | FILE_SKIP_EMPTY_LINES) ?: [] as $line) {
        if (preg_match('/^([0-9a-f]{16}) (\d{4}-\d{2}-\d{2})$/', trim($line), $m)) {
            $dates[$m[1]] = $m[2];
        }
    }
    return $dates;
}

/**
 * The withdrawn supporter ids of a file of them (PSRPT_SUPPORTER_REVOKED), in its order, each with the
 * day (UTC, YYYY-MM-DD) it was added when psrpt_looks_revoked_change() added it, else "".
 *
 * @return array<string, string>
 */
function psrpt_looks_revoked(string $file): array
{
    if ($file === '') {
        return [];
    }
    $dates = psrpt_looks_revoked_dates($file);
    $ids = [];
    foreach (@file($file, FILE_IGNORE_NEW_LINES | FILE_SKIP_EMPTY_LINES) ?: [] as $line) {
        $id = trim($line);
        if (preg_match('/^[0-9a-f]{16}$/', $id) && !isset($ids[$id])) {
            $ids[$id] = $dates[$id] ?? '';
        }
    }
    return $ids;
}

/**
 * Adds ids to a file of withdrawn supporter ids and takes others out of it, one change at a time (a
 * lock on the file). The new list is a whole file moved into place, so that the servers reading it
 * never see half of it; its other lines stay as they were. The day each id was added goes into
 * "<file>.dates", for the operator. Gives whether the list was stored; false for no file ("").
 *
 * @param list<string> $add
 * @param list<string> $remove
 */
function psrpt_looks_revoked_change(string $file, array $add, array $remove, int $now): bool
{
    $ids = fn (array $list): array => array_values(array_unique(array_filter(array_map('strval', $list), fn ($id) => (bool) preg_match('/^[0-9a-f]{16}$/', $id))));
    $add = $ids($add);
    $remove = $ids($remove);
    for ($try = 0; $file !== '' && $try < 5; $try++) {
        $handle = @fopen($file, 'c+');
        if ($handle === false) {
            return false;
        }
        if (!flock($handle, LOCK_EX)) {
            fclose($handle);
            return false;
        }
        // Another change moved its new file into place while this one waited for the lock: lock that one
        clearstatcache(true, $file);
        $path = @stat($file);
        $open = fstat($handle);
        if ($path === false || $open === false || $path['ino'] !== $open['ino']) {
            flock($handle, LOCK_UN);
            fclose($handle);
            continue;
        }
        $text = (string) stream_get_contents($handle);
        $kept = array_values(array_filter($text === '' ? [] : explode("\n", rtrim($text, "\n")), fn ($line) => !in_array(trim($line), $remove, true)));
        $listed = array_map('trim', $kept);
        $new = array_values(array_filter($add, fn ($id) => !in_array($id, $listed, true)));
        $lines = array_merge($kept, $new);
        $result = $lines ? implode("\n", $lines) . "\n" : '';
        // A folder the server may not write into: the file itself, in place
        $ok = $result === $text || psrpt_looks_replace($file, $result)
            || (ftruncate($handle, 0) && rewind($handle) && fwrite($handle, $result) === strlen($result) && fflush($handle));
        if ($ok) {
            $dates = array_intersect_key(psrpt_looks_revoked_dates($file), array_flip(array_merge($listed, $new)));
            foreach ($new as $id) {
                $dates[$id] = gmdate('Y-m-d', $now);
            }
            $out = '';
            foreach ($dates as $id => $day) {
                $out .= "$id $day\n";
            }
            psrpt_looks_replace($file . '.dates', $out); // for the operator only: the list itself is what counts
        }
        flock($handle, LOCK_UN);
        fclose($handle);
        return $ok;
    }
    return false;
}

// ------------------------------------------------------------------ downloads

/**
 * One day's folder of counts: [packs fetched, keys and installations that fetched, those of them that
 * reached the day's limit].
 *
 * @return array{0: int, 1: int, 2: int}
 */
function psrpt_looks_count_day(string $day_dir, int $limit): array
{
    $day = [0, 0, 0];
    foreach (glob($day_dir . DIRECTORY_SEPARATOR . '*') ?: [] as $file) {
        $fetched = preg_match('/^[0-9a-f]{64}$/', basename($file)) ? (int) @file_get_contents($file) : 0;
        if ($fetched > 0) {
            $day = [$day[0] + $fetched, $day[1] + 1, $day[2] + ($fetched >= $limit ? 1 : 0)];
        }
    }
    return $day;
}

/**
 * The packs fetched per day (UTC), the newest first: the days still in count folders, and the ones
 * before as psrpt_looks_counts_sweep() kept them in counts/days.txt. Each [packs, keys and
 * installations, those at the day's limit].
 *
 * @return array<string, array{0: int, 1: int, 2: int}>
 */
function psrpt_looks_downloads(string $counts, int $limit): array
{
    $days = [];
    foreach (@file($counts . DIRECTORY_SEPARATOR . 'days.txt', FILE_IGNORE_NEW_LINES | FILE_SKIP_EMPTY_LINES) ?: [] as $line) {
        if (preg_match('/^(\d{4}-\d{2}-\d{2}) (\d{1,9}) (\d{1,9}) (\d{1,9})$/', trim($line), $m)) {
            $days[$m[1]] = [(int) $m[2], (int) $m[3], (int) $m[4]];
        }
    }
    foreach (glob($counts . DIRECTORY_SEPARATOR . '????-??-??', GLOB_ONLYDIR) ?: [] as $dir) {
        $days[basename($dir)] = psrpt_looks_count_day($dir, $limit);
    }
    krsort($days);
    return $days;
}

/**
 * Clears the count folders of the days before yesterday (UTC), after keeping their sums in
 * counts/days.txt ("<day> <packs> <keys and installations> <at the limit>" a line, no key, id or hash),
 * for two years. One request does it while others pass.
 */
function psrpt_looks_counts_sweep(string $counts, int $limit, int $now): void
{
    $lock = @fopen($counts . DIRECTORY_SEPARATOR . 'lock', 'c');
    if ($lock === false) {
        return;
    }
    if (!flock($lock, LOCK_EX | LOCK_NB)) {
        fclose($lock);
        return;
    }
    $old = array_filter(glob($counts . DIRECTORY_SEPARATOR . '????-??-??', GLOB_ONLYDIR) ?: [], fn ($dir) => basename($dir) < gmdate('Y-m-d', $now - 86400));
    if ($old) {
        $days = psrpt_looks_downloads($counts, $limit);
        $text = '';
        foreach (array_reverse($days, true) as $day => [$packs, $who, $full]) {
            $text .= $day >= gmdate('Y-m-d', $now - 731 * 86400) && $day < gmdate('Y-m-d', $now - 86400) ? "$day $packs $who $full\n" : '';
        }
        // The sums first: a folder that stays after a failure is counted again, never lost
        if (psrpt_looks_replace($counts . DIRECTORY_SEPARATOR . 'days.txt', $text)) {
            foreach ($old as $dir) {
                foreach (glob($dir . DIRECTORY_SEPARATOR . '*') ?: [] as $file) {
                    @unlink($file);
                }
                @rmdir($dir);
            }
        }
    }
    flock($lock, LOCK_UN);
    fclose($lock);
}

/** The commands for whoever runs it (the comment at the top); gives the exit status. */
function psrpt_looks_cli(array $args): int
{
    $dir = psrpt_looks_setting('PSRPT_LOOKS_DIR', PSRPT_LOOKS_DIR);
    $codes = psrpt_looks_codes_dir($dir);
    $command = (string) ($args[0] ?? '');
    if ($command === 'issue' && count($args) >= 3 && trim((string) $args[1]) !== '') {
        $known = psrpt_looks_list($dir);
        $looks = [];
        foreach (array_slice($args, 2) as $id) {
            if (!isset($known[(string) $id])) {
                fwrite(STDERR, 'looks.json has no look "' . $id . "\"\n");
                return 1;
            }
            $looks[(string) $id] = (string) $id;
        }
        $code = psrpt_looks_code_create($codes, array_values($looks), trim((string) $args[1]));
        if ($code === null) {
            fwrite(STDERR, "the code could not be stored in $codes\n");
            return 1;
        }
        fwrite(STDOUT, $code . "\n" . 'for ' . implode(', ', $looks) . '; its packs name ' . psrpt_looks_stamp(hash('sha256', trim((string) $args[1]))) . "\n");
        return 0;
    }
    if ($command === 'find' && count($args) === 2) {
        $found = 0;
        foreach (glob($codes . DIRECTORY_SEPARATOR . '*.json') ?: [] as $file) {
            $record = json_decode((string) @file_get_contents($file), true);
            $order = is_array($record) && is_string($record['order'] ?? null) ? $record['order'] : '';
            if ($order === '' || ($args[1] !== psrpt_looks_stamp($order) && hash('sha256', (string) $args[1]) !== $order)) {
                continue;
            }
            $found++;
            fwrite(STDOUT, $file . "\n    " . implode(', ', array_filter((array) ($record['looks'] ?? []), 'is_string'))
                . '; made ' . gmdate('Y-m-d H:i', (int) ($record['created'] ?? 0)) . ' UTC; on ' . count((array) ($record['owners'] ?? []))
                . ' installation(s); its packs name ' . psrpt_looks_stamp($order) . "\n");
        }
        fwrite(STDOUT, $found === 0 ? "no code\n" : "deleting a code's file withdraws it\n");
        return $found === 0 ? 1 : 0;
    }
    if ($command === 'pool' && count($args) === 3 && $args[1] === 'skip' && (int) $args[2] >= 1) {
        // After a restore: ids given after the backup are not in the ledger any more. Ids are given
        // in the file's order, so the next ones are passed over, never to be given twice.
        $lock = psrpt_looks_members_lock($codes);
        $used = psrpt_looks_pool_used($codes);
        $skip = array_slice(array_values(array_filter(array_keys(psrpt_looks_pool($codes)), fn ($id) => !isset($used[$id]))), 0, (int) $args[2]);
        $ok = $lock !== null && (!$skip || @file_put_contents($codes . DIRECTORY_SEPARATOR . 'pool-used.txt', implode("\n", $skip) . "\n", FILE_APPEND) !== false);
        if ($lock !== null) {
            flock($lock, LOCK_UN);
            fclose($lock);
        }
        fwrite($ok ? STDOUT : STDERR, $ok ? count($skip) . " ids passed over\n" : "the ledger could not be written\n");
        return $ok ? 0 : 1;
    }
    if ($command === 'pool' && count($args) === 1) {
        $state = psrpt_looks_pool_state($codes);
        fwrite(STDOUT, psrpt_looks_pool_file($codes) . ': ' . $state['ids'] . ' ids, ' . $state['free'] . ' never given; every id has keys up to '
            . ($state['last'] !== '' ? $state['last'] . ' (until ' . gmdate('Y-m-d', $state['last_exp']) . ' UTC)' : 'no month at all')
            . ($state['waiting'] > 0 ? '; ' . $state['waiting'] . ' place(s) of memberships wait for an id' : '')
            . ($state['short'] ? '; a member got the last key there is' : '') . "\n");
        return 0;
    }
    if (($command === 'member' || $command === 'revoke') && count($args) === 2 && preg_match('/^[0-9a-f]{16}$/', (string) $args[1])) {
        $found = psrpt_looks_member_by_id($codes, (string) $args[1]);
        if ($found === null) {
            fwrite(STDERR, "no membership has the id {$args[1]}\n");
            return 1;
        }
        if ($command === 'revoke') {
            $ids = psrpt_looks_member_revoke($codes, $found[0], time());
            if ($ids === null) {
                fwrite(STDERR, "the membership could not be ended (is PSRPT_SUPPORTER_REVOKED set and writable?)\n");
                return 1;
            }
            fwrite(STDOUT, 'ended; withdrawn: ' . implode(' ', $ids) . "\n");
            $found[1] = psrpt_looks_member_read($codes, $found[0]) ?? $found[1];
        }
        fwrite(STDOUT, psrpt_looks_member_text($found[0], $found[1]));
        return 0;
    }
    fwrite(STDERR, "usage: php psrpt_looks.php issue <order> <look id> [<look id> ...]\n"
        . "       php psrpt_looks.php find <o-... | order>\n"
        . "       php psrpt_looks.php pool [skip <n>]\n"
        . "       php psrpt_looks.php member <supporter id>\n"
        . "       php psrpt_looks.php revoke <supporter id>\n");
    return 2;
}

// ------------------------------------------------------------------ the request

// Another file of the project's own may use the functions above: the Ko-fi webhook of the
// project's shop makes the codes for the looks bought there. It defines PSRPT_LOOKS_LIBRARY first.
if (defined('PSRPT_LOOKS_LIBRARY')) {
    return;
}
if (PHP_SAPI === 'cli') {
    exit(psrpt_looks_cli(array_slice((array) ($_SERVER['argv'] ?? []), 1)));
}
// Web pages have no business here: only the app asks, and it sends no Origin
if (isset($_SERVER['HTTP_ORIGIN'])) {
    psrpt_looks_answer(403, ['ok' => false, 'error' => 'the looks are for the app, not for web pages']);
}
$dir = psrpt_looks_setting('PSRPT_LOOKS_DIR', PSRPT_LOOKS_DIR);
if ($dir === '' || !is_dir($dir)) {
    psrpt_looks_answer(503, ['ok' => false, 'error' => 'this server has no looks']);
}
// Never served, should the folder end up under the web root after all
psrpt_looks_deny($dir);
$released = psrpt_looks_released($dir);

$method = $_SERVER['REQUEST_METHOD'] ?? 'GET';
if ($method !== 'POST') {
    if (($_GET['v'] ?? '1') !== '1') {
        psrpt_looks_answer(400, ['ok' => false, 'error' => 'these looks only know version 1 of the protocol']);
    }
    if (isset($_GET['preview'])) {
        $id = psrpt_looks_id($_GET['preview']);
        if ($id === null || !isset($released[$id]) || !$released[$id]['preview']) {
            psrpt_looks_answer(404, ['ok' => false, 'error' => 'no such preview']);
        }
        $file = $dir . DIRECTORY_SEPARATOR . basename($id) . '.jpg';
        header('Content-Type: image/jpeg');
        header('Content-Length: ' . (string) filesize($file));
        header('Cache-Control: public, max-age=86400');
        header('X-Content-Type-Options: nosniff');
        header("Content-Security-Policy: default-src 'none'");
        readfile($file); // nosemgrep: php.lang.security.injection.tainted-filename.tainted-filename - an id of a-z, 0-9 and -, listed in looks.json, under basename()
        exit;
    }
    psrpt_looks_answer(200, ['ok' => true, 'looks' => array_values($released)]);
}

if (($_POST['v'] ?? '') !== '1') {
    psrpt_looks_answer(400, ['ok' => false, 'error' => 'these looks only know version 1 of the protocol']);
}
$action = $_POST['action'] ?? '';
$codes = psrpt_looks_codes_dir($dir);

if ($action === 'redeem') {
    // A code from a Ko-fi order, for this installation: up to PSRPT_LOOKS_OWNERS_PER_CODE of them.
    // Guessing is no way in: 80 bits a code, and the edge's limit per address in front.
    $owner = psrpt_looks_owner($_POST['owner'] ?? null);
    if ($owner === null) {
        psrpt_looks_answer(400, ['ok' => false, 'error' => 'the app sent no token of its own; update the app']);
    }
    $code = psrpt_looks_code($_POST['code'] ?? null);
    if ($code === null) {
        psrpt_looks_answer(400, ['ok' => false, 'error' => 'this is not a code: a code has 16 letters and digits, such as ABCD-EFGH-JKLM-NPQR']);
    }
    $locked = psrpt_looks_lock(psrpt_looks_code_file($codes, $code), false);
    if ($locked === null) {
        psrpt_looks_answer(404, ['ok' => false, 'error' => 'this code is not known; check it against the e-mail']);
    }
    [$handle, $record] = $locked;
    $looks = is_array($record['looks'] ?? null) ? array_values(array_filter($record['looks'], fn ($l) => psrpt_looks_id($l) !== null)) : [];
    $owners = is_array($record['owners'] ?? null) ? array_values(array_filter($record['owners'], 'is_string')) : [];
    $member = is_string($record['member'] ?? null) && psrpt_looks_member_file($codes, $record['member']) !== null ? $record['member'] : '';
    if (!$looks && $member === '') {
        psrpt_looks_unlock($handle);
        psrpt_looks_answer(503, ['ok' => false, 'error' => 'this code cannot be read right now, try again']);
    }
    if (!in_array($owner, $owners, true)) {
        // A membership of more places (a venue) takes one installation for each
        $most = max(1, (int) psrpt_looks_setting('PSRPT_LOOKS_OWNERS_PER_CODE', (string) PSRPT_LOOKS_OWNERS_PER_CODE),
            $member !== '' ? (int) (psrpt_looks_member_read($codes, $member)['want'] ?? 0) : 0);
        if (count($owners) >= $most) {
            psrpt_looks_unlock($handle);
            psrpt_looks_answer(403, ['ok' => false, 'error' => "this code is already in use on $most computers; it works on no more"]);
        }
        $record['owners'] = array_merge($owners, [$owner]);
        if (!psrpt_looks_unlock($handle, $record)) {
            psrpt_looks_answer(503, ['ok' => false, 'error' => 'this code cannot be redeemed right now, try again']);
        }
    } else {
        psrpt_looks_unlock($handle);
    }
    // The installation's list of its codes, so that it fetches the looks and renews its key later
    // without the code. Should this fail, redeeming the code again mends it.
    $owners_dir = $codes . DIRECTORY_SEPARATOR . 'owners';
    $indexed = (is_dir($owners_dir) || @mkdir($owners_dir, 0700, true) || is_dir($owners_dir))
        ? psrpt_looks_lock($owners_dir . DIRECTORY_SEPARATOR . $owner . '.json', true) : null;
    if ($indexed === null) {
        psrpt_looks_answer(503, ['ok' => false, 'error' => 'this code cannot be redeemed right now, try again']);
    }
    [$handle, $index] = $indexed;
    $list = is_array($index['codes'] ?? null) ? array_values(array_filter($index['codes'], 'is_string')) : [];
    $code_hash = hash('sha256', $code);
    if (!psrpt_looks_unlock($handle, in_array($code_hash, $list, true) ? null : ['codes' => array_merge($list, [$code_hash])])) {
        psrpt_looks_answer(503, ['ok' => false, 'error' => 'this code cannot be redeemed right now, try again']);
    }
    psrpt_looks_answer(200, ['ok' => true, 'looks' => $looks] + ($member !== '' ? psrpt_looks_member_key($codes, $member, $owner, true, time()) : []));
}

if ($action === 'renew') {
    // The installation's supporter key from a membership it redeemed a code of: the app asks while
    // its key runs out within days, and keeps the old one when the membership has ended
    $owner = psrpt_looks_owner($_POST['owner'] ?? null);
    if ($owner === null) {
        psrpt_looks_answer(400, ['ok' => false, 'error' => 'the app sent no token of its own; update the app']);
    }
    $index = json_decode((string) @file_get_contents($codes . DIRECTORY_SEPARATOR . 'owners' . DIRECTORY_SEPARATOR . $owner . '.json'), true); // nosemgrep: php.lang.security.injection.tainted-filename.tainted-filename - the codes folder and a sha256 hash of the token, never the caller's text
    $best = null;
    foreach (is_array($index) && is_array($index['codes'] ?? null) ? $index['codes'] : [] as $code_hash) {
        $record = is_string($code_hash) && preg_match('/^[0-9a-f]{64}$/', $code_hash)
            ? json_decode((string) @file_get_contents($codes . DIRECTORY_SEPARATOR . $code_hash . '.json'), true) : null; // nosemgrep: php.lang.security.injection.tainted-filename.tainted-filename - 64 hex digits checked just before, in the codes folder
        $member = is_array($record) && is_string($record['member'] ?? null) ? $record['member'] : '';
        if ($member === '' || psrpt_looks_member_file($codes, $member) === null || !in_array($owner, (array) ($record['owners'] ?? []), true)) {
            continue;
        }
        $answer = psrpt_looks_member_key($codes, $member, $owner, true, time());
        if ($answer['member'] === 'active' && ($best === null || $best['member'] !== 'active' || $answer['until'] > $best['until'])) {
            $best = $answer;
        } elseif ($best === null || ($best['member'] !== 'active' && $answer['member'] === 'waiting')) {
            $best = $answer;
        }
    }
    if ($best === null) {
        psrpt_looks_answer(404, ['ok' => false, 'error' => 'no membership was redeemed in this app']);
    }
    psrpt_looks_answer(200, ['ok' => true] + $best);
}

if ($action !== 'get') {
    psrpt_looks_answer(400, ['ok' => false, 'error' => 'unknown action']);
}
$id = psrpt_looks_id($_POST['id'] ?? null);
if ($id === null || !isset($released[$id])) {
    psrpt_looks_answer(404, ['ok' => false, 'error' => 'no such look']);
}
if (($_POST['key'] ?? '') === '' && ($_POST['owner'] ?? '') !== '') {
    // A look bought on Ko-fi: a code this installation redeemed covers it
    $owner = psrpt_looks_owner($_POST['owner']);
    $licensee = $owner === null ? null : psrpt_looks_covered($codes, $owner, $id);
    if ($owner === null || $licensee === null) {
        psrpt_looks_answer(403, ['ok' => false, 'error' => 'no code redeemed in this app covers this look']);
    }
    $count_name = 'psrpt-looks-owner:' . $owner;
    $enough = 'this app fetched enough looks for today; try again tomorrow';
} else {
    $supporter = psrpt_looks_supporter($_POST['key'] ?? null);
    if (is_string($supporter)) {
        psrpt_looks_answer(403, ['ok' => false, 'error' => $supporter]);
    }
    $licensee = $supporter['id'];
    $count_name = 'psrpt-looks:' . $supporter['id'];
    $enough = 'this key fetched enough looks for today; try again tomorrow';
}
// The day's limit per key or installation: a count under a hash of it, one folder per day (UTC);
// days before yesterday are cleared on the way, their sums kept for the operator
$limit = max(1, (int) psrpt_looks_setting('PSRPT_LOOKS_PER_KEY_DAY', (string) PSRPT_LOOKS_PER_KEY_DAY));
$counts = $dir . DIRECTORY_SEPARATOR . 'counts';
$today = gmdate('Y-m-d');
if (!is_dir($counts . DIRECTORY_SEPARATOR . $today) && !@mkdir($counts . DIRECTORY_SEPARATOR . $today, 0700, true)
    && !is_dir($counts . DIRECTORY_SEPARATOR . $today)) {
    psrpt_looks_answer(503, ['ok' => false, 'error' => 'the looks cannot count right now, try again']);
}
psrpt_looks_counts_sweep($counts, $limit, time());
$count_file = $counts . DIRECTORY_SEPARATOR . $today . DIRECTORY_SEPARATOR . hash('sha256', $count_name);
$handle = @fopen($count_file, 'c+'); // nosemgrep: php.lang.security.injection.tainted-filename.tainted-filename - the looks folder, a day and a sha256 hash, never the caller's text
if ($handle === false || !flock($handle, LOCK_EX)) {
    psrpt_looks_answer(503, ['ok' => false, 'error' => 'the looks cannot count right now, try again']);
}
$fetched = (int) stream_get_contents($handle);
if ($fetched >= $limit) {
    psrpt_looks_answer(429, ['ok' => false, 'code' => 'rate_limited', 'error' => $enough]);
}
ftruncate($handle, 0);
rewind($handle);
fwrite($handle, (string) ($fetched + 1));
fflush($handle);
flock($handle, LOCK_UN);
fclose($handle);

// The pack with its licensee in front: '{"licensee":"<key id or o-...>",' and the rest of the file after its '{'
$file = $dir . DIRECTORY_SEPARATOR . basename($id) . '.psrptpack';
$pack = @fopen($file, 'rb'); // nosemgrep: php.lang.security.injection.tainted-filename.tainted-filename - an id of a-z, 0-9 and -, listed in looks.json, under basename()
if ($pack === false || fread($pack, 1) !== '{') {
    psrpt_looks_answer(503, ['ok' => false, 'error' => 'this look cannot be read right now']);
}
$stamp = '{"licensee":"' . $licensee . '",';
header('Content-Type: application/octet-stream');
header('Content-Length: ' . (string) (filesize($file) - 1 + strlen($stamp)));
header('Content-Disposition: attachment; filename="' . $id . '.psrptpack"');
header('Cache-Control: no-store');
header('X-Content-Type-Options: nosniff');
echo $stamp; // nosemgrep: php.lang.security.injection.echoed-request.echoed-request - application/octet-stream with nosniff; a key id of 16 hex digits or "o-" and 16 hex digits of a hash
fpassthru($pack);
fclose($pack);
