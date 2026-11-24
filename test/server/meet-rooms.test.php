<?php
// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The meeting point and the room list (server/meeting-point, server/rooms) as a server that
// protects itself runs them: browser pages only from the list of origins, the app always, a
// settings file next to the script, and the room list's limit of rooms per address.
//
//   php test/server/meet-rooms.test.php
//
// Starts PHP's built-in server with copies of both files in a folder of its own.

declare(strict_types=1);

$root = dirname(__DIR__, 2);
$work = sys_get_temp_dir() . '/psrpt-meet-rooms-test-' . bin2hex(random_bytes(4));
mkdir($work . '/site', 0700, true);
copy($root . '/server/meeting-point/psrpt_meet.php', $work . '/site/psrpt_meet.php');
copy($root . '/server/rooms/psrpt_rooms.php', $work . '/site/psrpt_rooms.php');
// The settings as a site would keep them, next to the scripts
file_put_contents($work . '/site/psrpt_meet.config.php', "<?php return ['PSRPT_MEET_DIR' => " . var_export($work . '/meet', true)
    . ", 'PSRPT_MEET_ORIGINS' => 'https://crypto90.github.io, https://gamernova.net/'];\n");
file_put_contents($work . '/site/psrpt_rooms.config.php', "<?php return ['PSRPT_ROOMS_DIR' => " . var_export($work . '/rooms', true)
    . ", 'PSRPT_ROOMS_ORIGINS' => 'https://crypto90.github.io', 'PSRPT_ROOMS_PER_ADDRESS' => 2];\n");

$socket = stream_socket_server('tcp://127.0.0.1:0');
$name = (string) stream_socket_get_name($socket, false);
fclose($socket);
$port = (int) substr((string) strrchr($name, ':'), 1);
$log = $work . '/server.log';
$process = proc_open([PHP_BINARY, '-d', 'display_errors=0', '-d', 'log_errors=1', '-d', 'error_reporting=-1', '-S', '127.0.0.1:' . $port, '-t', $work . '/site'],
    [0 => ['file', '/dev/null', 'r'], 1 => ['file', $log, 'a'], 2 => ['file', $log, 'a']], $pipes, null, ['PSRPT_MEET_DIR' => '', 'PSRPT_ROOMS_DIR' => ''] + getenv());
for ($i = 0; $i < 100; $i++) {
    $probe = @fsockopen('127.0.0.1', $port, $errno, $error, 0.2);
    if ($probe) {
        fclose($probe);
        break;
    }
    usleep(50000);
}
$base = 'http://127.0.0.1:' . $port . '/';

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
$stored = '';
foreach (glob($work . '/rooms/*') ?: [] as $file) {
    $stored .= (string) @file_get_contents($file);
}
check('rooms: the address is kept nowhere, only its keyed hash', strpos($stored, '127.0.0.1') === false && strpos($stored, '"by":"') !== false);

$text = (string) @file_get_contents($log);
check('no warning, notice or error', preg_match('/(Warning|Notice|Deprecated|Fatal error|Parse error)/', $text) === 0, $text);

proc_terminate($process);
proc_close($process);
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
