<?php
// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The room links (server/links/psrpt_links.php) as a server runs them: only supporter keys
// claim a name, a name stays its owner's, the invite while one hosts, a page from elsewhere
// refused, and keys that ran out or were withdrawn.
//
//   php test/server/links.test.php
//
// Makes its own supporter key pair with sodium, the way coplay's supporter keys are signed.

declare(strict_types=1);

$root = dirname(__DIR__, 2);
$work = sys_get_temp_dir() . '/psrpt-links-test-' . bin2hex(random_bytes(4));
mkdir($work . '/site', 0700, true);
copy($root . '/server/links/psrpt_links.php', $work . '/site/psrpt_links.php');

$pair = sodium_crypto_sign_keypair();
$secret = sodium_crypto_sign_secretkey($pair);
$b64 = fn(string $bin): string => rtrim(strtr(base64_encode($bin), '+/', '-_'), '=');
$public = $b64(sodium_crypto_sign_publickey($pair));
$key = function (string $id, int $exp, ?string $with = null) use ($secret, $b64): string {
    $payload = '{"v":1,"id":"' . $id . '","exp":' . $exp . '}';
    return 'psrpt-s1.' . $b64($payload) . '.' . $b64(sodium_crypto_sign_detached($payload, $with ?? $secret));
};
file_put_contents($work . '/revoked.txt', "00000000000000ff\n");
file_put_contents($work . '/site/psrpt_links.config.php', "<?php return ['PSRPT_LINKS_DIR' => " . var_export($work . '/links', true)
    . ", 'PSRPT_SUPPORTER_PUBKEY' => " . var_export($public, true) . ", 'PSRPT_SUPPORTER_REVOKED' => " . var_export($work . '/revoked.txt', true)
    . ", 'PSRPT_LINKS_ORIGINS' => 'https://play.gamernova.net', 'PSRPT_LINKS_REFRESH_MS' => 1000, 'PSRPT_LINKS_TTL' => 2];\n");

$socket = stream_socket_server('tcp://127.0.0.1:0');
$name = (string) stream_socket_get_name($socket, false);
fclose($socket);
$port = (int) substr((string) strrchr($name, ':'), 1);
$log = $work . '/server.log';
$process = proc_open([PHP_BINARY, '-d', 'display_errors=0', '-d', 'log_errors=1', '-d', 'error_reporting=-1', '-S', '127.0.0.1:' . $port, '-t', $work . '/site'],
    [0 => ['file', '/dev/null', 'r'], 1 => ['file', $log, 'a'], 2 => ['file', $log, 'a']], $pipes, null, ['PSRPT_LINKS_DIR' => ''] + getenv());
for ($i = 0; $i < 100; $i++) {
    $probe = @fsockopen('127.0.0.1', $port, $errno, $error, 0.2);
    if ($probe) {
        fclose($probe);
        break;
    }
    usleep(50000);
}
$url = 'http://127.0.0.1:' . $port . '/psrpt_links.php';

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

/** [status, decoded body] */
function call(string $url, string $method, array $fields = [], array $headers = []): array
{
    $context = stream_context_create(['http' => ['method' => $method, 'ignore_errors' => true, 'timeout' => 10,
        'header' => implode("\r\n", array_merge(['Content-Type: application/x-www-form-urlencoded'], $headers)),
        'content' => $method === 'POST' ? http_build_query($fields) : '']]);
    $target = $method === 'GET' && $fields ? $url . '?' . http_build_query($fields) : $url;
    $stream = @fopen($target, 'r', false, $context);
    if ($stream === false) {
        return [0, null];
    }
    $body = (string) stream_get_contents($stream);
    $status = 0;
    foreach (stream_get_meta_data($stream)['wrapper_data'] ?? [] as $line) {
        if (is_string($line) && preg_match('/^HTTP\/\S+\s+([0-9]{3})/', $line, $m)) {
            $status = (int) $m[1];
        }
    }
    fclose($stream);
    return [$status, json_decode($body, true)];
}

$ann = $key('a1a1a1a1a1a1a1a1', time() + 3600);
$ann_renewed = $key('a1a1a1a1a1a1a1a1', time() + 7200);
$ben = $key('b2b2b2b2b2b2b2b2', time() + 3600);
$invite = 'psrpt://-/AAAAAAAAAAAAAAAAAAAAAA?meet=https://gamernova.net/api/psrpt_meet.php';
$web = 'https://play.gamernova.net/#AAAAAAAAAAAAAAAAAAAAAA?meet=https://gamernova.net/api/psrpt_meet.php';

[$s, $b] = call($url, 'GET', ['v' => '1', 'name' => 'nico']);
check('an unknown link: 404', $s === 404, [$s, $b]);
// The one list of withdrawn keys, for the relay and the other servers: well-formed ids only
file_put_contents($work . '/revoked.txt', "00000000000000ff\nnot an id\n00000000000000ff\n0123456789abcdef\n");
$revoked = (string) @file_get_contents($url . '?v=1&revoked=1');
check('the withdrawn ids, one per line, nothing else', $revoked === "00000000000000ff\n0123456789abcdef\n", $revoked);
file_put_contents($work . '/revoked.txt', "00000000000000ff\n");
[$s, $b] = call($url, 'POST', ['v' => '1', 'action' => 'set', 'name' => 'nico', 'invite' => $invite]);
check('without a key nobody claims a name', $s === 403, [$s, $b]);
[$s, $b] = call($url, 'POST', ['v' => '1', 'action' => 'set', 'name' => 'nico', 'key' => 'psrpt-s1.abc.def', 'invite' => $invite]);
check('nor with something that is no key', $s === 403, [$s, $b]);
[$s, $b] = call($url, 'POST', ['v' => '1', 'action' => 'check', 'name' => 'nico', 'key' => $ann]);
check('a free name says so', $s === 200 && $b['free'] === true && $b['yours'] === false, [$s, $b]);
[$s, $b] = call($url, 'POST', ['v' => '1', 'action' => 'set', 'name' => 'nico', 'key' => $ann, 'invite' => $invite, 'web' => $web]);
check('a supporter claims it', $s === 200 && $b['ok'] === true && $b['refresh'] === 1000, [$s, $b]);
[$s, $b] = call($url, 'GET', ['v' => '1', 'name' => 'nico']);
check('and it leads to the session', $s === 200 && $b['live'] === true && $b['invite'] === $invite && $b['web'] === $web && $b['since'] > 0, [$s, $b]);
check('... spelt as its name when no spelling came', ($b['spelling'] ?? null) === 'nico', $b);
// A viewer queue: the link names it and hands out no invite; without a queue an invite is needed
[$s, $b] = call($url, 'POST', ['v' => '1', 'action' => 'set', 'name' => 'nico', 'key' => $ann, 'invite' => '', 'queue' => '0123456789abcdef']);
check('a streamer with a viewer queue sets no invite', $s === 200 && $b['ok'] === true, [$s, $b]);
[$s, $b] = call($url, 'GET', ['v' => '1', 'name' => 'nico']);
check('... and the link leads to the queue, not to the room', $s === 200 && $b['live'] === false && ($b['queue'] ?? '') === '0123456789abcdef'
    && !isset($b['invite']) && !isset($b['web']), [$s, $b]);
[$s, $b] = call($url, 'POST', ['v' => '1', 'action' => 'set', 'name' => 'nico', 'key' => $ann, 'invite' => '', 'queue' => '../x']);
check('a queue that is none', $s === 400, [$s, $b]);
[$s, $b] = call($url, 'POST', ['v' => '1', 'action' => 'set', 'name' => 'nico', 'key' => $ann, 'invite' => '']);
check('no invite and no queue', $s === 400, [$s, $b]);
[$s, $b] = call($url, 'POST', ['v' => '1', 'action' => 'set', 'name' => 'nico', 'key' => $ann, 'invite' => $invite, 'web' => $web]);
[$s, $b] = call($url, 'GET', ['v' => '1', 'name' => 'nico']);
check('the queue off: the invite again, no queue', $s === 200 && $b['live'] === true && $b['invite'] === $invite && !isset($b['queue']), [$s, $b]);
[$s, $b] = call($url, 'GET', ['v' => '1', 'name' => 'nico'], ['Origin: https://play.gamernova.net']);
check('the project\'s page reads it', $s === 200 && $b['live'] === true, [$s, $b]);
[$s, $b] = call($url, 'GET', ['v' => '1', 'name' => 'nico'], ['Origin: https://example.com']);
check('another page is refused', $s === 403, [$s, $b]);
// "controltogether://", the project's scheme since 0.9.0, is taken as well; then back to the invite of before
$ct_invite = 'controltogether://' . substr($invite, strlen('psrpt://'));
[$s, $b] = call($url, 'POST', ['v' => '1', 'action' => 'set', 'name' => 'nico', 'key' => $ann, 'invite' => $ct_invite, 'web' => $web]);
check('an invite with controltogether:// is taken too', $s === 200 && $b['ok'] === true, [$s, $b]);
[$s, $b] = call($url, 'GET', ['v' => '1', 'name' => 'nico']);
check('... and given as it came', $s === 200 && $b['invite'] === $ct_invite, [$s, $b]);
[$s, $b] = call($url, 'POST', ['v' => '1', 'action' => 'set', 'name' => 'nico', 'key' => $ann, 'invite' => 'ftp://x', 'web' => $web]);
check('another scheme is not', $s === 400, [$s, $b]);
call($url, 'POST', ['v' => '1', 'action' => 'set', 'name' => 'nico', 'key' => $ann, 'invite' => $invite, 'web' => $web]);
[$s, $b] = call($url, 'POST', ['v' => '1', 'action' => 'set', 'name' => 'nico', 'key' => $ben, 'invite' => $invite]);
check('somebody else cannot take it', $s === 409, [$s, $b]);
[$s, $b] = call($url, 'POST', ['v' => '1', 'action' => 'check', 'name' => 'nico', 'key' => $ben]);
check('... and is told it is not free', $s === 200 && $b['free'] === false, [$s, $b]);
[$s, $b] = call($url, 'POST', ['v' => '1', 'action' => 'clear', 'name' => 'nico', 'key' => $ben]);
check('nor clear it', $s === 403, [$s, $b]);
[$s, $b] = call($url, 'POST', ['v' => '1', 'action' => 'set', 'name' => 'nico', 'key' => $ann_renewed, 'invite' => $invite]);
check('a renewed key (the same id) keeps it', $s === 200, [$s, $b]);
[$s, $b] = call($url, 'POST', ['v' => '1', 'action' => 'clear', 'name' => 'nico', 'key' => $ann]);
check('the owner says it stopped', $s === 200, [$s, $b]);
[$s, $b] = call($url, 'GET', ['v' => '1', 'name' => 'nico']);
check('then nobody hosts on it', $s === 200 && $b['live'] === false && !isset($b['invite']), [$s, $b]);

// An app that never says it stopped: the invite goes stale
call($url, 'POST', ['v' => '1', 'action' => 'set', 'name' => 'nico', 'key' => $ann, 'invite' => $invite]);
sleep(3);
[$s, $b] = call($url, 'GET', ['v' => '1', 'name' => 'nico']);
check('an invite not sent again counts as not hosting', $s === 200 && $b['live'] === false, [$s, $b]);

// One name per supporter: another one gives the first back
[$s, $b] = call($url, 'POST', ['v' => '1', 'action' => 'set', 'name' => 'nico-plays', 'key' => $ann, 'invite' => $invite]);
check('a supporter moves to another name', $s === 200, [$s, $b]);
[$s] = call($url, 'GET', ['v' => '1', 'name' => 'nico']);
check('... and the old one is free again', $s === 404, $s);
[$s, $b] = call($url, 'POST', ['v' => '1', 'action' => 'set', 'name' => 'nico', 'key' => $ben, 'invite' => $invite]);
check('... for somebody else', $s === 200, [$s, $b]);

// The owner's spelling: the same name, capitals where its owner wants them
[$s, $b] = call($url, 'POST', ['v' => '1', 'action' => 'set', 'name' => 'nico', 'key' => $ben, 'invite' => $invite, 'spelling' => 'NiCo']);
check('the owner sends a spelling', $s === 200, [$s, $b]);
[$s, $b] = call($url, 'GET', ['v' => '1', 'name' => 'nico']);
check('... and the link says it', $s === 200 && ($b['spelling'] ?? null) === 'NiCo' && $b['name'] === 'nico', [$s, $b]);
[$s, $b] = call($url, 'GET', ['v' => '1', 'name' => 'NICO']);
check('the link typed with capitals is the same link', $s === 200 && $b['name'] === 'nico' && $b['live'] === true, [$s, $b]);
[$s, $b] = call($url, 'POST', ['v' => '1', 'action' => 'set', 'name' => 'nico', 'key' => $ben, 'invite' => $invite]);
[$s, $b] = call($url, 'GET', ['v' => '1', 'name' => 'nico']);
check('an app that sends none (0.8.0) keeps it', ($b['spelling'] ?? null) === 'NiCo', [$s, $b]);
foreach (['Nico2', 'Ni-co', 'Ni<o', "N\u{0130}CO", 'nico ', ' Nico', ''] as $wrong) {
    [$s, $b] = call($url, 'POST', ['v' => '1', 'action' => 'set', 'name' => 'nico', 'key' => $ben, 'invite' => $invite, 'spelling' => $wrong]);
    [, $read] = call($url, 'GET', ['v' => '1', 'name' => 'nico']);
    check("not a spelling of nico: '$wrong', the invite is kept all the same", $s === 200 && ($read['spelling'] ?? null) === 'NiCo', [$s, $b, $read]);
}
call($url, 'POST', ['v' => '1', 'action' => 'clear', 'name' => 'nico', 'key' => $ben]);
[$s, $b] = call($url, 'GET', ['v' => '1', 'name' => 'nico']);
check('not hosting keeps the spelling', $s === 200 && $b['live'] === false && ($b['spelling'] ?? null) === 'NiCo', [$s, $b]);
[$s, $b] = call($url, 'POST', ['v' => '1', 'action' => 'set', 'name' => 'nico', 'key' => $ben, 'invite' => $invite, 'spelling' => 'nico']);
[, $b] = call($url, 'GET', ['v' => '1', 'name' => 'nico']);
check('and small letters again', ($b['spelling'] ?? null) === 'nico', $b);

// Names
foreach (['ab', 'N1--co', '-nico', 'nico-', 'ni--co', str_repeat('a', 25), 'nico.x', ''] as $bad) {
    [$s] = call($url, 'GET', ['v' => '1', 'name' => $bad]);
    check("not a name: '$bad'", $s === 400, $s);
}
[$s, $b] = call($url, 'POST', ['v' => '1', 'action' => 'set', 'name' => 'support', 'key' => $ann, 'invite' => $invite]);
check('a reserved name is nobody\'s', $s === 409, [$s, $b]);
[$s, $b] = call($url, 'POST', ['v' => '1', 'action' => 'set', 'name' => 'okay', 'key' => $ann, 'invite' => 'https://evil.example/']);
check('an invite is an invite', $s === 400, [$s, $b]);
[$s, $b] = call($url, 'POST', ['v' => '1', 'action' => 'set', 'name' => 'okay', 'key' => $ann, 'invite' => $invite, 'web' => 'javascript:alert(1)']);
check('a web link is https', $s === 400, [$s, $b]);

// Keys
[$s, $b] = call($url, 'POST', ['v' => '1', 'action' => 'set', 'name' => 'late', 'key' => $key('c3c3c3c3c3c3c3c3', time() - 5), 'invite' => $invite]);
check('a key that ran out claims nothing', $s === 403 && $b['error'] === 'this key has run out', [$s, $b]);
[$s, $b] = call($url, 'POST', ['v' => '1', 'action' => 'set', 'name' => 'gone', 'key' => $key('00000000000000ff', time() + 3600), 'invite' => $invite]);
check('a withdrawn key claims nothing', $s === 403 && $b['error'] === 'this key was withdrawn', [$s, $b]);
$other = sodium_crypto_sign_secretkey(sodium_crypto_sign_keypair());
[$s, $b] = call($url, 'POST', ['v' => '1', 'action' => 'set', 'name' => 'fake', 'key' => $key('d4d4d4d4d4d4d4d4', time() + 3600, $other), 'invite' => $invite]);
check('a key of another key pair claims nothing', $s === 403 && $b['error'] === 'this key was not made by the project', [$s, $b]);

// Support that ends: the link says so
$short = $key('e5e5e5e5e5e5e5e5', time() + 2);
[$s] = call($url, 'POST', ['v' => '1', 'action' => 'set', 'name' => 'short', 'key' => $short, 'invite' => $invite]);
check('a short key claims a name', $s === 200, $s);
sleep(3);
[$s, $b] = call($url, 'GET', ['v' => '1', 'name' => 'short']);
check('after it ran out the link says the support ended', $s === 410, [$s, $b]);
[$s, $b] = call($url, 'POST', ['v' => '1', 'action' => 'set', 'name' => 'short', 'key' => $ben, 'invite' => $invite]);
check('... and stays its owner\'s for a while', $s === 409, [$s, $b]);

// What is kept: the name, the id, the invite; no addresses
$stored = '';
foreach (glob($work . '/links/*') ?: [] as $file) {
    $stored .= (string) @file_get_contents($file);
}
check('no address is kept', strpos($stored, '127.0.0.1') === false);
check('the folder is never served', is_file($work . '/links/.htaccess'));
$text = (string) @file_get_contents($log);
check('no warning, notice or error', preg_match('/(Warning|Notice|Deprecated|Fatal error|Parse error)/', $text) === 0, $text);

proc_terminate($process);
proc_close($process);
$remove = function (string $path) use (&$remove): void {
    if (is_dir($path) && !is_link($path)) {
        foreach (scandir($path) ?: [] as $n) {
            if ($n !== '.' && $n !== '..') {
                $remove("$path/$n");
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
