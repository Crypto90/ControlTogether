<?php
// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The meeting point and the room list (server/meeting-point, server/rooms) as a server that
// protects itself runs them: browser pages only from the list of origins, the app always, a
// settings file next to the script, and the room list's limit of rooms per address. Then the
// room list with the project's public key: supporters' rooms marked and first, other keys not.
// Last, the day's counts (PSRPT_MEET_STATS_DIR, PSRPT_ROOMS_STATS_DIR): numbers only, and nothing
// at all without the setting.
//
//   php test/server/meet-rooms.test.php
//
// Starts PHP's built-in server with copies of both files in a folder of its own, and a second
// one with the room list as a site with supporter keys runs it. Makes its own supporter key pair
// with sodium, the way coplay's supporter keys are signed.

declare(strict_types=1);

$root = dirname(__DIR__, 2);
$work = sys_get_temp_dir() . '/psrpt-meet-rooms-test-' . bin2hex(random_bytes(4));
mkdir($work . '/site', 0700, true);
copy($root . '/server/meeting-point/psrpt_meet.php', $work . '/site/psrpt_meet.php');
copy($root . '/server/rooms/psrpt_rooms.php', $work . '/site/psrpt_rooms.php');
// The settings as a site would keep them, next to the scripts
file_put_contents($work . '/site/psrpt_meet.config.php', "<?php return ['PSRPT_MEET_DIR' => " . var_export($work . '/meet', true)
    . ", 'PSRPT_MEET_ORIGINS' => 'https://crypto90.github.io, https://gamernova.net/', 'PSRPT_MEET_STATS_DIR' => "
    . var_export($work . '/stats', true) . "];\n");
file_put_contents($work . '/site/psrpt_rooms.config.php', "<?php return ['PSRPT_ROOMS_DIR' => " . var_export($work . '/rooms', true)
    . ", 'PSRPT_ROOMS_ORIGINS' => 'https://crypto90.github.io', 'PSRPT_ROOMS_PER_ADDRESS' => 2, 'PSRPT_ROOMS_CLIENT_HEADER' => 'X-Real-IP',"
    . " 'PSRPT_ROOMS_STATS_DIR' => "
    . var_export($work . '/stats', true) . "];\n");

// The second site: the room list with the project's public key (here a key pair of the test's own)
// and the room links' list of withdrawn ids
$pair = sodium_crypto_sign_keypair();
$secret = sodium_crypto_sign_secretkey($pair);
$b64 = fn(string $bin): string => rtrim(strtr(base64_encode($bin), '+/', '-_'), '=');
$public = $b64(sodium_crypto_sign_publickey($pair));
$key = function (string $id, int $exp, ?string $with = null) use ($secret, $b64): string {
    $payload = '{"v":1,"id":"' . $id . '","exp":' . $exp . '}';
    return 'psrpt-s1.' . $b64($payload) . '.' . $b64(sodium_crypto_sign_detached($payload, $with ?? $secret));
};
// The looks server's key for ownership proofs (a pair of the test's own too), and an installation's
$proof_pair = sodium_crypto_sign_keypair();
$proof_public = $b64(sodium_crypto_sign_publickey($proof_pair));
$install_pair = sodium_crypto_sign_keypair();
$proof = function (string $item, int $exp, ?string $inst = null, ?string $with = null) use ($proof_pair, $install_pair, $b64): string {
    $payload = '{"v":1,"inst":"' . ($inst ?? $b64(sodium_crypto_sign_publickey($install_pair))) . '","item":"' . $item . '","iat":' . (time() - 60)
        . ',"exp":' . $exp . '}';
    return 'psrpt-o1.' . $b64($payload) . '.' . $b64(sodium_crypto_sign_detached($payload, $with ?? sodium_crypto_sign_secretkey($proof_pair)));
};
$room_sig = fn(string $room_id, string $skin, ?string $with = null): string
    => $b64(sodium_crypto_sign_detached('psrpt-own1 skin in this room' . $room_id . $skin, $with ?? sodium_crypto_sign_secretkey($install_pair)));
mkdir($work . '/supporters', 0700, true);
copy($root . '/server/rooms/psrpt_rooms.php', $work . '/supporters/psrpt_rooms.php');
file_put_contents($work . '/revoked.txt', "00000000000000ff\n");
file_put_contents($work . '/supporters/psrpt_rooms.config.php', "<?php return ['PSRPT_ROOMS_DIR' => " . var_export($work . '/rooms2', true)
    . ", 'PSRPT_SUPPORTER_PUBKEY' => " . var_export($public, true) . ", 'PSRPT_SUPPORTER_REVOKED' => " . var_export($work . '/revoked.txt', true)
    . ", 'PSRPT_PROOF_PUBKEY' => " . var_export($proof_public, true)
    . ", 'PSRPT_ROOMS_STATS_DIR' => " . var_export($work . '/stats2', true) . "];\n");

// The third site: both as they come, with only their folders set: they count nothing
mkdir($work . '/plain', 0700, true);
copy($root . '/server/meeting-point/psrpt_meet.php', $work . '/plain/psrpt_meet.php');
copy($root . '/server/rooms/psrpt_rooms.php', $work . '/plain/psrpt_rooms.php');
file_put_contents($work . '/plain/psrpt_meet.config.php', "<?php return ['PSRPT_MEET_DIR' => " . var_export($work . '/meet3', true) . "];\n");
file_put_contents($work . '/plain/psrpt_rooms.config.php', "<?php return ['PSRPT_ROOMS_DIR' => " . var_export($work . '/rooms3', true) . "];\n");

/** PHP's built-in server for a folder: [process, base address]. */
function serve(string $folder, string $log): array
{
    $socket = stream_socket_server('tcp://127.0.0.1:0');
    $name = (string) stream_socket_get_name($socket, false);
    fclose($socket);
    $port = (int) substr((string) strrchr($name, ':'), 1);
    // Only the settings files count: nothing of the environment this test runs in
    $env = ['PSRPT_MEET_DIR' => '', 'PSRPT_ROOMS_DIR' => '', 'PSRPT_SUPPORTER_PUBKEY' => '', 'PSRPT_SUPPORTER_REVOKED' => '',
        'PSRPT_MEET_STATS_DIR' => '', 'PSRPT_ROOMS_STATS_DIR' => ''] + getenv();
    $process = proc_open([PHP_BINARY, '-d', 'display_errors=0', '-d', 'log_errors=1', '-d', 'error_reporting=-1', '-S', '127.0.0.1:' . $port, '-t', $folder],
        [0 => ['file', '/dev/null', 'r'], 1 => ['file', $log, 'a'], 2 => ['file', $log, 'a']], $pipes, null, $env);
    for ($i = 0; $i < 100; $i++) {
        $probe = @fsockopen('127.0.0.1', $port, $errno, $error, 0.2);
        if ($probe) {
            fclose($probe);
            break;
        }
        usleep(50000);
    }
    return [$process, 'http://127.0.0.1:' . $port . '/'];
}

$log = $work . '/server.log';
[$process, $base] = serve($work . '/site', $log);
[$process2, $base2] = serve($work . '/supporters', $log);
[$process3, $base3] = serve($work . '/plain', $log);

$checks = 0;
$failed = 0;
function check(string $what, bool $good, $detail = null): void
{
    global $checks, $failed;
    $checks++;
    if (!$good) {
        $failed++;
        echo "FAILED: $what\n";
        if ($detail !== null) {
            echo '  got: ', is_string($detail) ? $detail : json_encode($detail, JSON_UNESCAPED_SLASHES), "\n";
        }
    }
}

/** One request: [status, body]. */
function call(string $url, string $method, array $fields = [], array $headers = []): array
{
    $context = stream_context_create(['http' => ['method' => $method, 'ignore_errors' => true, 'timeout' => 10,
        'header' => implode("\r\n", array_merge(['Content-Type: application/x-www-form-urlencoded'], $headers)),
        'content' => $method === 'POST' ? http_build_query($fields) : '']]);
    $stream = @fopen($url, 'r', false, $context);
    if ($stream === false) {
        return [0, ''];
    }
    $body = (string) stream_get_contents($stream);
    $status = 0;
    foreach (stream_get_meta_data($stream)['wrapper_data'] ?? [] as $line) {
        if (is_string($line) && preg_match('/^HTTP\/\S+\s+([0-9]{3})/', $line, $m)) {
            $status = (int) $m[1];
        }
    }
    fclose($stream);
    return [$status, $body];
}

function b64(string $bytes): string
{
    return rtrim(strtr(base64_encode($bytes), '+/', '-_'), '=');
}

// ------------------------------------------------------------------ the meeting point

$note = ['v' => '1', 'room' => b64(random_bytes(16)), 'id' => bin2hex(random_bytes(8)), 'role' => 'h', 'note' => b64(random_bytes(40))];
[$status, $body] = call($base . 'psrpt_meet.php', 'POST', $note);
check('meet: the app (no Origin) is let in', $status === 200 && strpos($body, 'psrpt-meet 1') === 0, $body);
[$status, $body] = call($base . 'psrpt_meet.php', 'POST', $note, ['Origin: https://crypto90.github.io']);
check('meet: the project\'s page is let in', $status === 200, $body);
[$status, $body] = call($base . 'psrpt_meet.php', 'POST', $note, ['Origin: https://gamernova.net']);
check('meet: an origin written with a slash on the list counts', $status === 200, $body);
[$status, $body] = call($base . 'psrpt_meet.php', 'POST', $note, ['Origin: https://example.com']);
check('meet: another page is refused', $status === 403 && strpos($body, 'error this page may not use this meeting point') !== false, [$status, $body]);
[$status] = call($base . 'psrpt_meet.php', 'OPTIONS', [], ['Origin: https://example.com']);
check('meet: and asking first does not help', $status === 403, $status);
[$status] = call($base . 'psrpt_meet.php', 'POST', $note, ['Origin: null']);
check('meet: a page without an origin of its own ("null") is refused', $status === 403, $status);
check('meet: the folder from the settings file is used', is_dir($work . '/meet'));

// The day's count: a session opens with its host's first note, not with each one after
$day = gmdate('Y-m-d');
$meet_counts = function () use ($work, $day): array {
    return json_decode((string) @file_get_contents($work . '/stats/meet-' . $day . '.json'), true) ?: [];
};
$counts = $meet_counts();
check('meet count: the host that posted four times is one session, and the only one', ($counts['sessions'] ?? null) === 1 && ($counts['peak'] ?? null) === 1, $counts);
$meet = $base . 'psrpt_meet.php';
$guest = ['role' => 'g', 'id' => bin2hex(random_bytes(8)), 'note' => b64(random_bytes(40))] + $note;
call($meet, 'POST', $guest);
call($meet, 'POST', $guest);
check('meet count: a guest that finds its host is counted once, however often it posts', ($meet_counts()['guests'] ?? null) === 1, $meet_counts());
$nobody = ['room' => b64(random_bytes(16)), 'id' => bin2hex(random_bytes(8))] + $guest;
call($meet, 'POST', $nobody);
check('meet count: a guest whose host is not there is not', ($meet_counts()['guests'] ?? null) === 1, $meet_counts());
$second = ['room' => b64(random_bytes(16)), 'id' => bin2hex(random_bytes(8))] + $note;
call($meet, 'POST', $second);
check('meet count: a second session, and two at once', ($meet_counts()['sessions'] ?? null) === 2 && ($meet_counts()['peak'] ?? null) === 2, $meet_counts());
call($meet, 'POST', ['note' => ''] + $second);
call($meet, 'POST', $second);
check('meet count: a host that stopped and shares again opens a new one', ($meet_counts()['sessions'] ?? null) === 3 && ($meet_counts()['peak'] ?? null) === 2, $meet_counts());
$text = (string) @file_get_contents($work . '/stats/meet-' . $day . '.json');
check('meet count: numbers only, nothing of a room, an id or a note',
    array_keys($meet_counts()) === ['v', 'day', 'sessions', 'guests', 'peak', 'telling', 'joined', 'friends_in', 'friends_out']
    && strpos($text, $note['room']) === false
    && strpos($text, $note['id']) === false && strpos($text, hash('sha256', $note['room'])) === false && strpos($text, $guest['id']) === false, $text);
// What newer apps say: whether the room goes on, and how many friends got in or could not
$base_counts = $meet_counts();
$grew = function () use ($meet_counts, &$base_counts): array {
    $now = $meet_counts();
    $by = [];
    foreach ($now as $name => $value) {
        if ($name !== 'day' && $value !== ($base_counts[$name] ?? 0)) {
            $by[$name] = $value - ($base_counts[$name] ?? 0);
        }
    }
    $base_counts = $now;
    return $by;
};
$new = ['room' => b64(random_bytes(16)), 'id' => bin2hex(random_bytes(8))] + $note;
$meet_peak = $meet_counts()['peak'];
call($meet, 'POST', ['again' => '0'] + $new);
$by = $grew();
check('meet count: a new app\'s session is one that tells', ($by['sessions'] ?? 0) === 1 && ($by['telling'] ?? 0) === 1, $by);
call($meet, 'POST', ['again' => '1'] + $new);
check('meet count: its next note adds nothing', $grew() === []);
call($meet, 'POST', ['again' => '1', 'in' => '1', 'first' => '1'] + $new);
check('meet count: its first friend got in', $grew() === ['joined' => 1, 'friends_in' => 1]);
call($meet, 'POST', ['again' => '1', 'in' => '2'] + $new);
check('meet count: two more friends, still one room', $grew() === ['friends_in' => 2]);
call($meet, 'POST', ['again' => '1', 'out' => '1'] + $new);
check('meet count: a friend who could not get in', $grew() === ['friends_out' => 1]);
call($meet, 'POST', ['note' => ''] + $new);
call($meet, 'POST', ['again' => '1'] + $new);
check('meet count: a room that goes on after a nap is no session more', $grew() === []);
call($meet, 'POST', ['again' => '1', 'in' => '99999', 'out' => '-3'] + $new);
check('meet count: no number is taken that makes no sense', $grew() === []);
call($meet, 'POST', ['again' => '1', 'in' => '999'] + $new);
check('meet count: and none is larger than a room', $grew() === ['friends_in' => 16]);
call($meet, 'POST', ['room' => b64(random_bytes(16)), 'id' => bin2hex(random_bytes(8)), 'again' => '0', 'in' => '1'] + $guest);
check('meet count: a guest tells nothing', $grew() === []);
check('meet count: only the count of the day in its folder', array_map('basename', glob($work . '/stats/*') ?: []) === ['meet-' . $day . '.json'], glob($work . '/stats/*'));

// ------------------------------------------------------------------ the room list

function room(string $id, string $token): array
{
    return ['v' => '1', 'action' => 'announce', 'id' => $id, 'token' => $token, 'title' => 'Evening', 'lang' => 'en', 'game' => 'A game',
        'host' => 'Nova', 'players' => '1', 'max' => '4', 'policy' => 'ask', 'control' => 'all', 'web' => '1',
        'invite' => 'psrpt://-/' . b64(random_bytes(16)), 'proto' => '7'];
}

[$status, $body] = call($base . 'psrpt_rooms.php', 'GET', [], ['Origin: https://crypto90.github.io']);
check('rooms: the project\'s page reads the list', $status === 200 && (json_decode($body, true)['ok'] ?? null) === true, $body);
[$status, $body] = call($base . 'psrpt_rooms.php', 'GET', [], ['Origin: https://example.com']);
check('rooms: another page is refused', $status === 403, [$status, $body]);
[$status] = call($base . 'psrpt_rooms.php', 'GET');
check('rooms: the app reads the list', $status === 200, $status);

$ids = [bin2hex(random_bytes(8)), bin2hex(random_bytes(8)), bin2hex(random_bytes(8))];
$tokens = [bin2hex(random_bytes(16)), bin2hex(random_bytes(16)), bin2hex(random_bytes(16))];
[$s1] = call($base . 'psrpt_rooms.php', 'POST', room($ids[0], $tokens[0]));
[$s2] = call($base . 'psrpt_rooms.php', 'POST', room($ids[1], $tokens[1]));
[$s3, $b3] = call($base . 'psrpt_rooms.php', 'POST', room($ids[2], $tokens[2]));
check('rooms: an address lists as many rooms as allowed', $s1 === 200 && $s2 === 200, [$s1, $s2]);
check('rooms: and no more', $s3 === 429 && (json_decode($b3, true)['error'] ?? '') === 'too many rooms from one address', [$s3, $b3]);
[$s] = call($base . 'psrpt_rooms.php', 'POST', room($ids[0], $tokens[0]));
check('rooms: a room already listed is announced again', $s === 200, $s);
call($base . 'psrpt_rooms.php', 'POST', ['v' => '1', 'action' => 'remove', 'id' => $ids[1], 'token' => $tokens[1]]);
[$s] = call($base . 'psrpt_rooms.php', 'POST', room($ids[2], $tokens[2]));
check('rooms: once one is gone, there is room for another', $s === 200, $s);
$list = json_decode(call($base . 'psrpt_rooms.php', 'GET')[1], true);
check('rooms: the list shows no hash of the announcer', strpos(json_encode($list), '"by"') === false && count($list['rooms'] ?? []) === 2, $list);
call($base . 'psrpt_rooms.php', 'POST', ['title' => '<b>Evening</b>', 'host' => '<Nova>', 'game' => 'I <3 it'] + room($ids[2], $tokens[2]));
$tagged = array_column(json_decode(call($base . 'psrpt_rooms.php', 'GET')[1], true)['rooms'] ?? [], null, 'id')[$ids[2]] ?? [];
check('rooms: a tag in a title or a name is no tag any more', [$tagged['title'] ?? '', $tagged['host'] ?? '', $tagged['game'] ?? '']
    === ['‹b›Evening‹/b›', '‹Nova›', 'I ‹3 it'], $tagged);
call($base . 'psrpt_rooms.php', 'POST', room($ids[2], $tokens[2]));
$stored = '';
foreach (glob($work . '/rooms/*') ?: [] as $file) {
    $stored .= (string) @file_get_contents($file);
}
check('rooms: the address is kept nowhere, only its keyed hash', strpos($stored, '127.0.0.1') === false && strpos($stored, '"by":"') !== false);

$rooms_counts = function (string $folder) use ($work, $day): array {
    return json_decode((string) @file_get_contents($work . '/' . $folder . '/rooms-' . $day . '.json'), true) ?: [];
};
$counts = $rooms_counts('stats');
check('rooms count: three rooms listed, the refused one not, at most two at once with two players',
    ($counts['rooms'] ?? null) === 3 && ($counts['peak_rooms'] ?? null) === 2 && ($counts['peak_players'] ?? null) === 2
    && ($counts['on_unknown'] ?? null) === 3 && ($counts['supporter_rooms'] ?? null) === 0, $counts);
call($base . 'psrpt_rooms.php', 'POST', ['players' => '3'] + room($ids[0], $tokens[0]));
$counts = $rooms_counts('stats');
check('rooms count: more players in a room raise the most at once, and it is not a new room',
    ($counts['peak_players'] ?? null) === 4 && ($counts['rooms'] ?? null) === 3, $counts);
call($base . 'psrpt_rooms.php', 'POST', ['players' => '1'] + room($ids[0], $tokens[0]));
check('rooms count: and fewer do not lower it', ($rooms_counts('stats')['peak_players'] ?? null) === 4, $rooms_counts('stats'));
$text = (string) @file_get_contents($work . '/stats/rooms-' . $day . '.json');
check('rooms count: numbers only, no title, game, name or id', strpos($text, 'Evening') === false && strpos($text, 'Nova') === false
    && strpos($text, 'A game') === false && strpos($text, $ids[0]) === false, $text);

// ------------------------------------------------------------------ supporters' rooms

// What a room said before supporters: a reader that does not know "supporter" finds all of it
$before = ['id', 'title', 'lang', 'game', 'host', 'players', 'max', 'policy', 'control', 'web', 'invite', 'proto', 'title_id', 'console',
    'cover', 'initials', 'twitch', 'faces', 'preview', 'since'];
$valid = $key('a1a1a1a1a1a1a1a1', time() + 3600);
[$s, $b] = call($base . 'psrpt_rooms.php', 'POST', ['supporter' => $valid] + room($ids[0], $tokens[0]));
check('supporters: a list without the project\'s public key takes a room with a key as any other', $s === 200, [$s, $b]);
$list = json_decode(call($base . 'psrpt_rooms.php', 'GET')[1], true)['rooms'] ?? [];
check('supporters: ... and marks no room', count($list) === 2 && array_column($list, 'supporter') === [false, false], $list);
check('supporters: every field of before is still there, and only "supporter" and "pad" are new',
    count($list) > 0 && array_keys($list[0]) === array_merge($before, ['supporter', 'pad']), $list[0] ?? null);

$rooms2 = $base2 . 'psrpt_rooms.php';
$room_ids = [];
$announce = function (string $what, array $extra = []) use ($rooms2, &$room_ids): array {
    $room_ids[$what] = bin2hex(random_bytes(8));
    return call($rooms2, 'POST', $extra + room($room_ids[$what], str_repeat(substr($room_ids[$what], 0, 8), 4)));
};
[$s, $b] = $announce('plain');
check('supporters: a room without a key is listed as before', $s === 200 && json_decode($b, true)['ok'] === true, [$s, $b]);
sleep(1); // open longer than the others: first of the rooms without a mark
[$s, $b] = $announce('supporter', ['supporter' => $valid]);
check('supporters: a room with a valid key is listed', $s === 200 && json_decode($b, true)['ok'] === true, [$s, $b]);
// A key whose payload was changed (a later expiry) keeps the old signature
[, $valid_payload, $valid_sig] = explode('.', $valid);
$other = sodium_crypto_sign_secretkey(sodium_crypto_sign_keypair());
$not_marked = [
    'forged' => $key('b2b2b2b2b2b2b2b2', time() + 3600, $other),
    'changed' => 'psrpt-s1.' . $b64('{"v":1,"id":"a1a1a1a1a1a1a1a1","exp":' . (time() + 999999) . '}') . '.' . $valid_sig,
    'expired' => $key('c3c3c3c3c3c3c3c3', time() - 5),
    'revoked' => $key('00000000000000ff', time() + 3600),
    'not a key' => 'psrpt-s1.abc.def',
    'empty' => '',
];
foreach ($not_marked as $what => $bad) {
    [$s, $b] = $announce($what, ['supporter' => $bad]);
    check("supporters: a room with a key that is $what is listed all the same", $s === 200 && json_decode($b, true)['ok'] === true, [$s, $b]);
}
[$s, $b] = $announce('array', ['supporter' => [$valid]]);
check('supporters: a key sent as a list is no key, and the room is listed all the same', $s === 200, [$s, $b]);
[$s, $b] = $announce('full', ['supporter' => $valid, 'players' => '4', 'max' => '4', 'console' => 'ps5']);
check('supporters: a full room with a valid key is listed', $s === 200, [$s, $b]);

$list = json_decode(call($rooms2, 'GET')[1], true)['rooms'] ?? [];
$by_id = array_flip($room_ids);
$order = array_map(fn(array $r): string => $by_id[$r['id']] ?? '?', $list);
$marked = array_map(fn(array $r): string => $by_id[$r['id']] ?? '?', array_filter($list, fn(array $r): bool => ($r['supporter'] ?? null) === true));
check('supporters: only the rooms with a valid key are marked', array_values($marked) === ['supporter', 'full'], $order);
check('supporters: the supporter\'s room comes first, then the others as before (open longest first), full rooms last',
    count($order) === 10 && $order[0] === 'supporter' && $order[1] === 'plain' && $order[9] === 'full', $order);
check('supporters: the mark is true or false, nothing else', array_unique(array_map(fn(array $r) => gettype($r['supporter'] ?? null), $list)) === ['boolean'], $list);

// The key is checked with every announcement: without it again, the mark goes
call($rooms2, 'POST', room($room_ids['supporter'], str_repeat(substr($room_ids['supporter'], 0, 8), 4)));
$list = json_decode(call($rooms2, 'GET')[1], true)['rooms'] ?? [];
$order = array_map(fn(array $r): string => $by_id[$r['id']] ?? '?', $list);
check('supporters: announced without the key, the room has no mark and takes its place among the others',
    $order[0] === 'plain' && !in_array(true, array_column(array_slice($list, 0, 9), 'supporter'), true), $order);

// Only the mark is kept: never the key, its id, its payload or its signature, nor of the keys not taken
$stored = '';
foreach (glob($work . '/rooms2/*') ?: [] as $file) {
    $stored .= (string) @file_get_contents($file);
}
$leaks = [];
foreach (array_merge([$valid, $valid_payload, $valid_sig, 'a1a1a1a1a1a1a1a1', 'psrpt-s1.'], array_filter(array_values($not_marked))) as $secret_part) {
    if (strpos($stored, $secret_part) !== false) {
        $leaks[] = $secret_part;
    }
}
check('supporters: no key, id or part of a key in the data folder', $leaks === [] && strpos($stored, '"supporter":true') !== false, $leaks);
$text = (string) @file_get_contents($log);
check('supporters: nor in the log', strpos($text, 'psrpt-s1.') === false && strpos($text, 'a1a1a1a1a1a1a1a1') === false && strpos($text, $valid_sig) === false);

$counts = $rooms_counts('stats2');
check('rooms count: ten rooms, two of them a supporter\'s, one on a PS5, the others from apps that do not say',
    ($counts['rooms'] ?? null) === 10 && ($counts['supporter_rooms'] ?? null) === 2 && ($counts['on_ps5'] ?? null) === 1
    && ($counts['on_unknown'] ?? null) === 9 && ($counts['peak_rooms'] ?? null) === 10 && ($counts['peak_players'] ?? null) === 13, $counts);
check('rooms count: no key in the count', strpos((string) @file_get_contents($work . '/stats2/rooms-' . $day . '.json'), 'psrpt-s1.') === false);

// Game computers (docs/game-computer.md): counted apart, as a part of the computers' rooms
[$s] = $announce('gc pc', ['console' => 'pc', 'gc' => '1']);
check('game computer: a room on one is listed', $s === 200, $s);
$announce('gc xbox', ['console' => 'xbox', 'gc' => '1']);
$announce('pc', ['console' => 'pc']);
$announce('gc ps5?', ['console' => 'ps5', 'gc' => '1']);
[$s] = $announce('gc bad', ['console' => 'pc', 'gc' => '2']);
check('game computer: a mark that is not 0 or 1 makes the room malformed', $s === 400, $s);
$counts = $rooms_counts('stats2');
check('rooms count: game computers are a part of the computers (pc and xbox), nothing else',
    ($counts['rooms'] ?? null) === 14 && ($counts['on_pc'] ?? null) === 2 && ($counts['on_xbox'] ?? null) === 1
    && ($counts['on_gc'] ?? null) === 2 && ($counts['on_ps5'] ?? null) === 2, $counts);
$list = json_decode(call($rooms2, 'GET')[1], true)['rooms'] ?? [];
check('game computer: the list itself says nothing new', count($list) > 0 && array_keys($list[0]) === array_merge($before, ['supporter', 'pad']), $list[0] ?? null);

// ------------------------------------------------------------------ the host's controller

// A free colour goes with any room; a skin with its proof and the installation's signature over
// this room, or in a supporter's room; anything else lists the room without one (docs/controller-skins.md "Where friends see it")
$pad_of = function (string $what) use ($rooms2, &$room_ids) {
    foreach (json_decode(call($rooms2, 'GET')[1], true)['rooms'] ?? [] as $r) {
        if ($r['id'] === $room_ids[$what]) {
            return $r['pad'];
        }
    }
    return 'not listed';
};
$skin = fn(string $id, string $shape = 'ds'): string => json_encode(['kind' => 'skin', 'id' => $id, 'shape' => $shape]);
$announce('colour', ['pad' => json_encode(['kind' => 'colour', 'colour' => 'PS5 (cosmic red)', 'own' => 'Xbox (white)', 'shape' => 'xb'])]);
check('pad: a free colour on the Xbox with its own colour is listed as it is', $pad_of('colour')
    === ['kind' => 'colour', 'colour' => 'PS5 (cosmic red)', 'own' => 'Xbox (white)', 'shape' => 'xb'], $pad_of('colour'));
$announce('colour ds', ['pad' => json_encode(['kind' => 'colour', 'colour' => 'PS5', 'own' => 'Xbox (white)', 'shape' => 'ds'])]);
check('pad: the Xbox\'s own colour does not go with the PS5 shape', $pad_of('colour ds') === ['kind' => 'colour', 'colour' => 'PS5', 'shape' => 'ds'],
    $pad_of('colour ds'));
$room_ids['owned'] = bin2hex(random_bytes(8));
[$s] = call($rooms2, 'POST', ['pad' => $skin('night-drive'), 'pad_proof' => $proof('skin:night-drive', time() + 3600),
    'pad_sig' => $room_sig($room_ids['owned'], 'night-drive')] + room($room_ids['owned'], str_repeat(substr($room_ids['owned'], 0, 8), 4)));
check('pad: a skin with its proof and the signature over the room is listed', $s === 200
    && $pad_of('owned') === ['kind' => 'skin', 'id' => 'night-drive', 'shape' => 'ds'], $pad_of('owned'));
$other_pair = sodium_crypto_sign_keypair();
$bad_skins = [
    'no proof' => [],
    'a proof of another skin' => ['pad_proof' => $proof('skin:arcade-candy', time() + 3600)],
    'a proof of a look' => ['pad_proof' => $proof('look:night-drive', time() + 3600)],
    'a proof run out' => ['pad_proof' => $proof('skin:night-drive', time() - 5)],
    'a proof not made by the project' => ['pad_proof' => $proof('skin:night-drive', time() + 3600, null, sodium_crypto_sign_secretkey($other_pair))],
    'a proof of another installation' => ['pad_proof' => $proof('skin:night-drive', time() + 3600, $b64(sodium_crypto_sign_publickey($other_pair)))],
    'a signature over another room' => ['pad_proof' => $proof('skin:night-drive', time() + 3600), 'sig_room' => '0123456789abcdef'],
    'no signature' => ['pad_proof' => $proof('skin:night-drive', time() + 3600), 'no_sig' => true],
];
foreach ($bad_skins as $what => $how) {
    $room_ids[$what] = bin2hex(random_bytes(8));
    $fields = ['pad' => $skin('night-drive')];
    if (isset($how['pad_proof'])) {
        $fields['pad_proof'] = $how['pad_proof'];
    }
    if (!isset($how['no_sig'])) {
        $fields['pad_sig'] = $room_sig($how['sig_room'] ?? $room_ids[$what], 'night-drive');
    }
    [$s] = call($rooms2, 'POST', $fields + room($room_ids[$what], str_repeat(substr($room_ids[$what], 0, 8), 4)));
    check("pad: a skin with $what lists the room without a controller", $s === 200 && $pad_of($what) === null, [$s, $pad_of($what)]);
}
$announce('supporter skin', ['supporter' => $valid, 'pad' => $skin('velvet-crown', 'ds4')]);
check('pad: a supporter\'s room shows any skin without a proof', $pad_of('supporter skin') === ['kind' => 'skin', 'id' => 'velvet-crown', 'shape' => 'ds4'],
    $pad_of('supporter skin'));
foreach (['not json' => '{kind', 'a skin id with dots' => $skin('../x'), 'a colour not ours' => json_encode(['kind' => 'colour', 'colour' => 'Gold']),
    'another kind' => json_encode(['kind' => 'look', 'id' => 'x']), 'a list' => '[1,2]'] as $what => $bad) {
    [$s] = $announce($what, ['supporter' => $valid, 'pad' => $bad]);
    check("pad: $what lists the room without a controller", $s === 200 && $pad_of($what) === null, [$s, $pad_of($what)]);
}
$stored = '';
foreach (glob($work . '/rooms2/*') ?: [] as $file) {
    $stored .= (string) @file_get_contents($file);
}
check('pad: no proof or signature is kept', strpos($stored, 'psrpt-o1.') === false && strpos($stored, '"pad":{"kind":"skin","id":"night-drive"') !== false);

// ------------------------------------------------------------------ addresses a listener for both families writes as IPv6

$from = function (string $address) use ($base): int {
    return call($base . 'psrpt_rooms.php', 'POST', room(bin2hex(random_bytes(8)), bin2hex(random_bytes(16))), ['X-Real-IP: ' . $address])[0];
};
$answers = [$from('::ffff:198.51.100.1'), $from('::ffff:198.51.100.2'), $from('::ffff:198.51.100.3'), $from('::ffff:198.51.100.3'), $from('198.51.100.3')];
check('rooms: IPv4 addresses written as IPv6 are one each', $answers === [200, 200, 200, 200, 429], $answers);

// ------------------------------------------------------------------ nothing counted without the setting

call($base3 . 'psrpt_meet.php', 'POST', ['room' => b64(random_bytes(16))] + $note);
[$s] = call($base3 . 'psrpt_rooms.php', 'POST', room(bin2hex(random_bytes(8)), bin2hex(random_bytes(16))));
$written = array_merge(glob($work . '/meet3/*') ?: [], glob($work . '/rooms3/*') ?: []);
check('no setting: a session and a room are kept as before', $s === 200 && count($written) === 2, $written);
check('no setting: and nothing is counted anywhere', array_filter($written, fn(string $f): bool => substr($f, -5) === '.json') === []
    && count(glob($work . '/*/meet-*.json') ?: []) === 1 && count(glob($work . '/*/rooms-*.json') ?: []) === 2, glob($work . '/*/*.json'));

$text = (string) @file_get_contents($log);
check('no warning, notice or error', preg_match('/(Warning|Notice|Deprecated|Fatal error|Parse error)/', $text) === 0, $text);

proc_terminate($process);
proc_close($process);
proc_terminate($process2);
proc_close($process2);
proc_terminate($process3);
proc_close($process3);
$remove = function (string $path) use (&$remove): void {
    if (is_dir($path) && !is_link($path)) {
        foreach (scandir($path) ?: [] as $name) {
            if ($name !== '.' && $name !== '..') {
                $remove("$path/$name");
            }
        }
        @rmdir($path);
    } else {
        @unlink($path);
    }
};
$remove($work);

echo "$checks checks, $failed failed\n";
exit($failed === 0 ? 0 : 1);
