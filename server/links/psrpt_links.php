<?php
// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// ControlTogether room links.
//
// A supporter's own address, such as https://play.controltogether.com/r/nico, that always leads
// to the session they host right now, whatever invite it has (docs/supporters.md). The host's
// app tells this file the session's invite while it shares and takes it back when it stops;
// the page and the app ask for it by the link's name and join as with the invite itself.
//
// Only a supporter key (coplay/include/coplay/supporter.h) claims a name, checked with the
// project's public key alone. A name belongs to the key's id: a renewed key keeps it, and it
// stays reserved for PSRPT_LINKS_KEEP_DAYS after the support ended. Whoever knows a room link
// can join like with the invite, so a host who wants to choose lets people in by hand. This
// file keeps the current invite and the link's name, no IP addresses, and writes no log.
//
// One file, no dependencies but PHP's sodium (PHP 7.4 or newer). README.md next to it says
// how to install it. The project: https://github.com/Crypto90/ControlTogether
//
// Reading (GET):
//     ?v=1&revoked=1
//   answer: text/plain, the ids of withdrawn supporter keys, one per line (PSRPT_SUPPORTER_REVOKED):
//           the one list the project's relay and other servers fetch, so that a key is withdrawn in one place
//     ?v=1&name=<name>
//   answer: {"v":1,"ok":true,"name":"nico","spelling":"Nico","live":true,"invite":"psrpt://...","web":"https://...#...","since":<Unix time>}
//           {"v":1,"ok":true,"name":"nico","spelling":"Nico","live":false} while nobody hosts on it
//           {"v":1,"ok":true,"name":"nico","spelling":"Nico","live":false,"queue":"<16 hex>"} while its streamer's
//           viewer queue is on (docs/viewer-queue.md): no invite, a viewer gets in line instead
//           (the name in any capitals is the same link: "Nico" asks for "nico")
//           404 {"v":1,"ok":false,"error":"no such room link"}
//           410 {"v":1,"ok":false,"error":"..."} when the support behind it has ended
// A host (POST, form fields):
//     v=1 action=set name=<name> key=<supporter key> invite=<psrpt://...> web=<https://...#..., optional>
//         spelling=<the name as its owner writes it, "Nico", optional>
//         queue=<16 hex, optional>: the host's viewer queue is on; then the invite may be empty (it should:
//         nobody gets into the room without a ticket of the queue)
//         (claims the name the first time; a key whose id has another name moves it to this one;
//         without a spelling, the one kept so far stays)
//     v=1 action=clear name=<name> key=<supporter key>      (not hosting any more)
//     v=1 action=check name=<name> key=<supporter key>      (whether the name is free or already this key's)
//   answer: {"v":1,"ok":true,"name":"nico","refresh":300000} or {"v":1,"ok":false,"error":"..."}
//   ("refresh": how often, in milliseconds, a host sends its invite again while it shares)
// A name is 3 to 24 of a-z, 0-9 and "-", starting and ending with a letter or digit. Its spelling is the
// same name with capitals where its owner wants them, and nothing else: what the room's preview says
// (psrpt_room_preview.php), "Nico's room"; the link itself stays in small letters.

declare(strict_types=1);

// ------------------------------------------------------------------ settings
//
// Each one can also be set as an environment variable of the same name, or in a file
// psrpt_links.config.php next to this one that returns them as an array (an environment
// variable wins over the file, the file over the value here).

/** Folder for the links. Empty: "psrpt-links" in the system's temporary folder. Must not be reachable from the web. */
const PSRPT_LINKS_DIR = '';
/** The project's public key for supporter keys (base64url, 32 bytes). Empty: nobody can claim a link. */
const PSRPT_SUPPORTER_PUBKEY = '';
/** A file with withdrawn supporter ids, one per line. Empty: none. */
const PSRPT_SUPPORTER_REVOKED = '';
/** How often a host sends its invite again while it shares, in milliseconds. */
const PSRPT_LINKS_REFRESH_MS = 300000;
/** An invite not sent again for this many seconds counts as not hosting (an app that crashed). */
const PSRPT_LINKS_TTL = 900;
/** Days a name stays its owner's after the support ended, before somebody else may take it. */
const PSRPT_LINKS_KEEP_DAYS = 90;
/** Web pages that may use this from a browser, comma-separated origins; empty: every page (see psrpt_rooms.php). */
const PSRPT_LINKS_ORIGINS = '';
/** The header "Access-Control-Allow-Origin" for the web page; empty when a reverse proxy adds it. */
const PSRPT_LINKS_CORS = '';

/** Names nobody gets: they would look like the project's own. */
const PSRPT_LINKS_RESERVED = ['admin', 'api', 'app', 'gamernova', 'help', 'host', 'join', 'official', 'play',
    'psrpt', 'psremoteplaytogether', 'controltogether', 'playstation', 'sony', 'support', 'supporter', 'team', 'www'];

function psrpt_links_config(): array
{
    static $config = null;
    if ($config === null) {
        $file = __DIR__ . DIRECTORY_SEPARATOR . 'psrpt_links.config.php';
        $read = is_file($file) ? include $file : [];
        $config = is_array($read) ? $read : [];
    }
    return $config;
}

function psrpt_links_setting(string $name, $default)
{
    $value = getenv($name);
    if ($value === false || $value === '') {
        $config = psrpt_links_config();
        $value = isset($config[$name]) && is_scalar($config[$name]) ? (string) $config[$name] : '';
    }
    if ($value === '') {
        return $default;
    }
    return is_int($default) ? max(1, (int) $value) : $value;
}

function psrpt_links_cors(): void
{
    $cors = (string) psrpt_links_setting('PSRPT_LINKS_CORS', PSRPT_LINKS_CORS);
    if ($cors !== '' && preg_match('/^(\*|https?:\/\/[A-Za-z0-9.:\[\]-]+)$/', $cors)) {
        header('Access-Control-Allow-Origin: ' . $cors);
    }
}

/** @return never */
function psrpt_links_answer(int $status, array $body): void
{
    http_response_code($status);
    header('Content-Type: application/json; charset=utf-8');
    header('Cache-Control: no-store');
    header('X-Content-Type-Options: nosniff');
    header('X-Robots-Tag: noindex, nofollow');
    psrpt_links_cors();
    echo json_encode(['v' => 1] + $body, JSON_UNESCAPED_UNICODE | JSON_UNESCAPED_SLASHES);
    exit;
}

function psrpt_links_origin_allowed(): bool
{
    $list = trim((string) psrpt_links_setting('PSRPT_LINKS_ORIGINS', PSRPT_LINKS_ORIGINS));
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

function psrpt_links_dir(): ?string
{
    $dir = (string) psrpt_links_setting('PSRPT_LINKS_DIR', PSRPT_LINKS_DIR);
    if ($dir === '') {
        $dir = rtrim(sys_get_temp_dir(), '/\\') . DIRECTORY_SEPARATOR . 'psrpt-links';
    }
    if (!is_dir($dir) && !@mkdir($dir, 0700, true) && !is_dir($dir)) {
        return null;
    }
    // Never served, should the folder end up under the web root after all
    $deny = $dir . DIRECTORY_SEPARATOR . '.htaccess';
    if (!is_file($deny)) {
        @file_put_contents($deny, "Require all denied\n");
    }
    return is_writable($dir) ? $dir : null;
}

function psrpt_links_name($value): ?string
{
    if (!is_string($value) || !preg_match('/^[a-z0-9][a-z0-9-]{1,22}[a-z0-9]$/', $value) || strpos($value, '--') !== false) {
        return null;
    }
    return $value;
}

/** The name as its owner writes it: the same letters, digits and dashes, only capitals may differ; null otherwise. */
function psrpt_links_spelling($value, string $name): ?string
{
    if (!is_string($value) || !preg_match('/^[A-Za-z0-9-]{3,24}$/', $value) || strtolower($value) !== $name) {
        return null;
    }
    return $value;
}

function psrpt_links_b64($text): ?string
{
    if (!is_string($text) || !preg_match('/^[A-Za-z0-9_-]+$/', $text)) {
        return null;
    }
    $bin = base64_decode(strtr($text, '-_', '+/'), true);
    return $bin === false ? null : $bin;
}

/**
 * A supporter key's id and expiry when it is valid now; a string saying why not otherwise.
 * Exactly what coplay's CheckSupporterKey() takes (supporter.h).
 *
 * @return array{id: string, exp: int}|string
 */
function psrpt_links_supporter($key)
{
    if (!function_exists('sodium_crypto_sign_verify_detached')) {
        return 'this server cannot check supporter keys (PHP without sodium)';
    }
    $pub = psrpt_links_b64((string) psrpt_links_setting('PSRPT_SUPPORTER_PUBKEY', PSRPT_SUPPORTER_PUBKEY));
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
    $payload = psrpt_links_b64($parts[0]);
    $sig = psrpt_links_b64($parts[1]);
    if ($payload === null || $sig === null || strlen($sig) !== SODIUM_CRYPTO_SIGN_BYTES
        || !preg_match('/^\{"v":1,"id":"([0-9a-f]{16})","exp":([1-9][0-9]{0,11})\}$/', $payload, $m)) {
        return 'this is not a supporter key';
    }
    if (!sodium_crypto_sign_verify_detached($sig, $payload, $pub)) {
        return 'this key was not made by the project';
    }
    $revoked_file = (string) psrpt_links_setting('PSRPT_SUPPORTER_REVOKED', PSRPT_SUPPORTER_REVOKED);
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

function psrpt_links_path(string $dir, string $kind, string $value): string
{
    // basename(): a hash never names a folder
    return $dir . DIRECTORY_SEPARATOR . basename(hash('sha256', $kind . ':' . $value)) . '.' . $kind;
}

function psrpt_links_read(string $path): ?array
{
    $raw = is_file($path) ? @file_get_contents($path) : false;
    $data = is_string($raw) ? json_decode($raw, true) : null;
    return is_array($data) ? $data : null;
}

function psrpt_links_write(string $path, array $data): bool
{
    $tmp = $path . '.' . bin2hex(random_bytes(6)) . '.tmp';
    if (@file_put_contents($tmp, json_encode($data, JSON_UNESCAPED_SLASHES)) === false) {
        return false;
    }
    return @rename($tmp, $path);
}

/** Whether a stored link still belongs to its owner (support running, or ended less than KEEP_DAYS ago). */
function psrpt_links_kept(array $link): bool
{
    $keep = (int) psrpt_links_setting('PSRPT_LINKS_KEEP_DAYS', PSRPT_LINKS_KEEP_DAYS);
    return (int) ($link['exp'] ?? 0) + $keep * 86400 > time();
}

// ------------------------------------------------------------------ the request

if (!psrpt_links_origin_allowed()) {
    psrpt_links_answer(403, ['ok' => false, 'error' => 'this page may not use these room links: a page of its own runs its own (one PHP file)']);
}
$dir = psrpt_links_dir();
if ($dir === null) {
    psrpt_links_answer(503, ['ok' => false, 'error' => 'the room links have nowhere to be kept']);
}
$refresh = (int) psrpt_links_setting('PSRPT_LINKS_REFRESH_MS', PSRPT_LINKS_REFRESH_MS);
$ttl = max((int) psrpt_links_setting('PSRPT_LINKS_TTL', PSRPT_LINKS_TTL), (int) ceil($refresh * 2 / 1000));

$method = $_SERVER['REQUEST_METHOD'] ?? 'GET';
if ($method === 'OPTIONS') {
    http_response_code(204);
    psrpt_links_cors();
    exit;
}
if ($method !== 'POST') {
    if (($_GET['v'] ?? '1') !== '1') {
        psrpt_links_answer(400, ['ok' => false, 'error' => 'these room links only know version 1 of the protocol']);
    }
    if (($_GET['revoked'] ?? '') === '1') {
        // Only well-formed ids leave: whatever else the file holds stays in it
        $revoked_file = (string) psrpt_links_setting('PSRPT_SUPPORTER_REVOKED', PSRPT_SUPPORTER_REVOKED);
        $lines = $revoked_file !== '' && is_file($revoked_file) ? (file($revoked_file, FILE_IGNORE_NEW_LINES | FILE_SKIP_EMPTY_LINES) ?: []) : [];
        $ids = array_values(array_unique(array_filter(array_map('trim', $lines), fn ($l) => (bool) preg_match('/^[0-9a-f]{16}$/', $l))));
        http_response_code(200);
        header('Content-Type: text/plain; charset=utf-8');
        header('Cache-Control: no-store');
        header('X-Content-Type-Options: nosniff');
        psrpt_links_cors();
        echo implode("\n", $ids) . ($ids ? "\n" : '');
        exit;
    }
    // A link typed with capitals is the same link
    $asked = $_GET['name'] ?? null;
    $name = psrpt_links_name(is_string($asked) && preg_match('/^[A-Za-z0-9-]{3,24}$/', $asked) ? strtolower($asked) : $asked);
    if ($name === null) {
        psrpt_links_answer(400, ['ok' => false, 'error' => 'a room link is 3 to 24 of a-z, 0-9 and -']);
    }
    $link = psrpt_links_read(psrpt_links_path($dir, 'link', $name));
    if ($link === null || !psrpt_links_kept($link)) {
        psrpt_links_answer(404, ['ok' => false, 'error' => 'no such room link']);
    }
    if ((int) $link['exp'] <= time()) {
        psrpt_links_answer(410, ['ok' => false, 'error' => 'the support behind this room link has ended']);
    }
    $fresh = (int) ($link['updated'] ?? 0) >= time() - $ttl;
    $live = ($link['invite'] ?? '') !== '' && $fresh;
    $answer = ['ok' => true, 'name' => $name, 'spelling' => psrpt_links_spelling($link['spelling'] ?? null, $name) ?? $name, 'live' => $live];
    if ($fresh && is_string($link['queue'] ?? null) && preg_match('/^[0-9a-f]{16}$/', $link['queue'])) {
        $answer['queue'] = $link['queue'];
    }
    if ($live) {
        $answer['invite'] = $link['invite'];
        if (($link['web'] ?? '') !== '') {
            $answer['web'] = $link['web'];
        }
        $answer['since'] = (int) ($link['since'] ?? 0);
    }
    psrpt_links_answer(200, $answer);
}

if (($_POST['v'] ?? '') !== '1') {
    psrpt_links_answer(400, ['ok' => false, 'error' => 'these room links only know version 1 of the protocol']);
}
$action = $_POST['action'] ?? '';
$name = psrpt_links_name($_POST['name'] ?? null);
if ($name === null) {
    psrpt_links_answer(400, ['ok' => false, 'error' => 'a room link is 3 to 24 of a-z, 0-9 and -, starting and ending with a letter or digit']);
}
$supporter = psrpt_links_supporter($_POST['key'] ?? null);
if (is_string($supporter)) {
    psrpt_links_answer(403, ['ok' => false, 'error' => $supporter]);
}
$path = psrpt_links_path($dir, 'link', $name);
$owner_path = psrpt_links_path($dir, 'owner', $supporter['id']);

$lock = @fopen($dir . DIRECTORY_SEPARATOR . 'links.lock', 'c');
if ($lock === false || !flock($lock, LOCK_EX)) {
    psrpt_links_answer(503, ['ok' => false, 'error' => 'busy, try again']);
}
$link = psrpt_links_read($path);
$taken = $link !== null && psrpt_links_kept($link) && ($link['id'] ?? '') !== $supporter['id'];
$mine = $link !== null && ($link['id'] ?? '') === $supporter['id'];

if ($action === 'check') {
    $free = !$taken && !in_array($name, PSRPT_LINKS_RESERVED, true);
    psrpt_links_answer(200, ['ok' => true, 'name' => $name, 'free' => $free, 'yours' => $mine]);
}
if ($action === 'clear') {
    if (!$mine) {
        psrpt_links_answer(403, ['ok' => false, 'error' => 'this room link is not yours']);
    }
    $link['invite'] = '';
    $link['web'] = '';
    $link['queue'] = '';
    $link['exp'] = $supporter['exp'];
    $link['updated'] = time();
    psrpt_links_write($path, $link);
    psrpt_links_answer(200, ['ok' => true, 'name' => $name, 'refresh' => $refresh]);
}
if ($action !== 'set') {
    psrpt_links_answer(400, ['ok' => false, 'error' => 'unknown action']);
}
if ($taken || (!$mine && in_array($name, PSRPT_LINKS_RESERVED, true))) {
    psrpt_links_answer(409, ['ok' => false, 'error' => 'this name belongs to somebody else']);
}
$invite = $_POST['invite'] ?? '';
$web = $_POST['web'] ?? '';
$queue = $_POST['queue'] ?? '';
if (!is_string($queue) || ($queue !== '' && !preg_match('/^[0-9a-f]{16}$/', $queue))) {
    psrpt_links_answer(400, ['ok' => false, 'error' => 'malformed queue']);
}
// "controltogether://" is the project's scheme since 0.9.0 (apps from then read both; they write "psrpt://" for now).
// With a viewer queue the invite may be empty.
if (!is_string($invite) || !($queue !== '' && $invite === '' || preg_match('/^(psrpt|controltogether):\/\/[!-~]{1,600}$/', $invite))
    || !is_string($web) || ($web !== '' && !preg_match('/^https:\/\/[!-~]{1,800}$/', $web))) {
    psrpt_links_answer(400, ['ok' => false, 'error' => 'malformed invite']);
}
// One name per supporter: taking another one gives the old one back
$owned = psrpt_links_read($owner_path);
if ($owned !== null && ($owned['name'] ?? '') !== $name) {
    $old_path = psrpt_links_path($dir, 'link', (string) $owned['name']);
    $old = psrpt_links_read($old_path);
    if ($old !== null && ($old['id'] ?? '') === $supporter['id']) {
        @unlink($old_path); // nosemgrep: php.lang.security.injection.tainted-filename.tainted-filename - the data folder plus a sha256 hash and a fixed ending, never a name itself
    }
}
$since = $mine && ($link['invite'] ?? '') === $invite ? (int) ($link['since'] ?? time()) : time();
// The spelling sent; without one (an app of 0.8.0), the owner's kept so far; else the name itself
$spelling = psrpt_links_spelling($_POST['spelling'] ?? null, $name)
    ?? ($mine ? psrpt_links_spelling($link['spelling'] ?? null, $name) : null) ?? $name;
$ok = psrpt_links_write($path, ['name' => $name, 'spelling' => $spelling, 'id' => $supporter['id'], 'exp' => $supporter['exp'],
    'invite' => $invite, 'web' => $invite === '' ? '' : $web, 'queue' => $queue, 'since' => $since, 'updated' => time()])
    && psrpt_links_write($owner_path, ['name' => $name]);
if (!$ok) {
    psrpt_links_answer(503, ['ok' => false, 'error' => 'the room link could not be kept']);
}
psrpt_links_answer(200, ['ok' => true, 'name' => $name, 'refresh' => $refresh]);
