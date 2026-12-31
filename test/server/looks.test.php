<?php
// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The looks for supporters and buyers (server/looks/psrpt_looks.php) as a server runs them: the
// list and the previews for everybody, a pack only for a valid supporter key or to an installation
// that redeemed a code for it, every pack stamped with whom it is for, looks before their day
// hidden (the next one told only by its day, its hint and its tease), web pages refused, nothing that is not a released look's file handed out, nothing
// personal kept; and a purchase got back with the e-mail address of its order (lost, move,
// release), never with the code alone.
//
//   php test/server/looks.test.php
//
// Makes its own supporter key pair with sodium, the way coplay's supporter keys are signed, and
// its own codes with the file's command for whoever runs it. Its mailer writes each e-mail into a
// file instead of sending it.

declare(strict_types=1);

$root = dirname(__DIR__, 2);
$work = sys_get_temp_dir() . '/psrpt-looks-test-' . bin2hex(random_bytes(4));
mkdir($work . '/site', 0700, true);
mkdir($work . '/looks', 0700, true);
copy($root . '/server/looks/psrpt_looks.php', $work . '/site/psrpt_looks.php');

$pair = sodium_crypto_sign_keypair();
$secret = sodium_crypto_sign_secretkey($pair);
$b64 = fn(string $bin): string => rtrim(strtr(base64_encode($bin), '+/', '-_'), '=');
$public = $b64(sodium_crypto_sign_publickey($pair));
$key = function (string $id, int $exp, ?string $with = null) use ($secret, $b64): string {
    $payload = '{"v":1,"id":"' . $id . '","exp":' . $exp . '}';
    return 'psrpt-s1.' . $b64($payload) . '.' . $b64(sodium_crypto_sign_detached($payload, $with ?? $secret));
};
file_put_contents($work . '/revoked.txt', "00000000000000ff\n");
// The mail marks' key, and a mailer that writes each e-mail into mail.log (as the website's
// psrpt_looks.config.php gives its own), its text and its HTML: with a file mail-fails it fails, with
// no-mailer both are left out, with text-mailer it is one of three parameters (text only, as before HTML)
$config = <<<'PHP'
<?php
$work = %WORK%;
return ['PSRPT_LOOKS_DIR' => $work . '/looks', 'PSRPT_SUPPORTER_PUBKEY' => %PUBKEY%, 'PSRPT_SUPPORTER_REVOKED' => $work . '/revoked.txt',
    'PSRPT_LOOKS_PER_KEY_DAY' => 3, 'PSRPT_LOOKS_MOVES_PER_DAY' => 5, 'PSRPT_LOOKS_CHOOSE_PER_DAY' => 6,
    // Three places here, as the cases below count them; without the setting a code takes six (checked below)
    'PSRPT_LOOKS_OWNERS_PER_CODE' => 3,
    // Bring your friends' networks: a test's own header names the caller's address
    'PSRPT_LOOKS_CLIENT_HEADER' => 'X-Test-Client',
    'PSRPT_LOOKS_ORIGINS' => is_file($work . '/page-origins') ? 'https://play.gamernova.net, https://crypto90.github.io/' : '',
    // A server of its own with no proxy in front: the page's origin back (gamernova.net leaves it to BunkerWeb)
    'PSRPT_LOOKS_CORS' => is_file($work . '/page-origins') ? 'origin' : '',
    'PSRPT_LOOKS_MAIL_KEY' => is_file($work . '/no-mailer') ? '' : 'test-mark-key',
    // Ownership proofs only where a case below wants them (its key file there)
    'PSRPT_LOOKS_PROOF_KEY' => is_file($work . '/proof.key') ? $work . '/proof.key' : '',
    'PSRPT_LOOKS_MAILER' => is_file($work . '/no-mailer') ? null : (is_file($work . '/text-mailer')
        ? function (string $to, string $subject, string $text) use ($work): bool {
            return file_put_contents($work . '/mail.log', json_encode(['to' => $to, 'subject' => $subject, 'text' => $text, 'html' => null]) . "\n", FILE_APPEND) !== false;
        }
        : function (string $to, string $subject, string $text, string $html) use ($work): bool {
            return !is_file($work . '/mail-fails')
                && file_put_contents($work . '/mail.log', json_encode(['to' => $to, 'subject' => $subject, 'text' => $text, 'html' => $html]) . "\n", FILE_APPEND) !== false;
        })];
PHP;
file_put_contents($work . '/site/psrpt_looks.config.php', strtr($config, ['%WORK%' => var_export($work, true), '%PUBKEY%' => var_export($public, true)]));

// Looks: two released, one on a day in the future, one listed without its pack
$pack = json_encode(['psrptpack' => 1, 'id' => 'neon-night', 'name' => 'Neon Night', 'files' => []]) . str_repeat(' ', 5000);
$ember = json_encode(['psrptpack' => 1, 'id' => 'ember', 'name' => 'Ember', 'files' => []]);
file_put_contents($work . '/looks/neon-night.psrptpack', $pack);
file_put_contents($work . '/looks/neon-night.jpg', "\xFF\xD8\xFF\xE0" . str_repeat('x', 100));
// More of Neon Night for the shop: two of its scenes, its ground, its music and its alerts' sounds (not its alerts); a
// later look's too
file_put_contents($work . '/looks/neon-night-brb.jpg', "\xFF\xD8\xFF\xE0" . str_repeat('b', 80));
file_put_contents($work . '/looks/neon-night-lobby.jpg', "\xFF\xD8\xFF\xE0" . str_repeat('l', 80));
file_put_contents($work . '/looks/neon-night-ground.jpg', "\xFF\xD8\xFF\xE0" . str_repeat('g', 80));
file_put_contents($work . '/looks/neon-night-music.mp3', "ID3" . str_repeat('m', 120));
file_put_contents($work . '/looks/neon-night-sounds.mp3', "ID3" . str_repeat('s', 90));
file_put_contents($work . '/looks/neon-night-other.jpg', "\xFF\xD8\xFF\xE0" . str_repeat('o', 80));
file_put_contents($work . '/looks/later-brb.jpg', "\xFF\xD8\xFF\xE0" . str_repeat('b', 80));
file_put_contents($work . '/looks/later-sounds.mp3', "ID3" . str_repeat('s', 90));
file_put_contents($work . '/looks/ember.psrptpack', $ember);
file_put_contents($work . '/looks/later.psrptpack', 'later');
file_put_contents($work . '/looks/secret.txt', 'not a look');
file_put_contents($work . '/looks/looks.json', json_encode(['looks' => [
    ['id' => 'neon-night', 'name' => 'Neon Night', 'version' => 2, 'from' => '2020-01-01', 'kofi' => '70827d3b8c'],
    // Made for a skin that is not its own (out before it, or a matching one): it names it
    ['id' => 'ember', 'name' => 'Ember', 'kofi' => '05630451B1', 'skin' => 'walnut'],
    ['id' => 'later', 'name' => 'Later', 'from' => gmdate('Y-m-d', time() + 40 * 86400), 'skin' => 'Not An Id'],
    ['id' => 'missing', 'name' => 'Missing'],
    ['id' => '../secret', 'name' => 'Escape'],
]]));

$socket = stream_socket_server('tcp://127.0.0.1:0');
$name = (string) stream_socket_get_name($socket, false);
fclose($socket);
$port = (int) substr((string) strrchr($name, ':'), 1);
$log = $work . '/server.log';
$process = proc_open([PHP_BINARY, '-d', 'display_errors=0', '-d', 'log_errors=1', '-d', 'error_reporting=-1', '-S', '127.0.0.1:' . $port, '-t', $work . '/site'],
    [0 => ['file', '/dev/null', 'r'], 1 => ['file', $log, 'a'], 2 => ['file', $log, 'a']], $pipes, null, ['PSRPT_LOOKS_DIR' => ''] + getenv());
for ($i = 0; $i < 100; $i++) {
    $probe = @fsockopen('127.0.0.1', $port, $errno, $error, 0.2);
    if ($probe) {
        fclose($probe);
        break;
    }
    usleep(50000);
}
$url = 'http://127.0.0.1:' . $port . '/psrpt_looks.php';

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
            echo '  got: ', is_string($detail) ? substr($detail, 0, 300) : json_encode($detail, JSON_UNESCAPED_SLASHES), "\n";
        }
    }
}

/** [status, raw body, decoded body or null, content type] */
function call(string $url, string $method, array $fields = [], array $headers = []): array
{
    $context = stream_context_create(['http' => ['method' => $method, 'ignore_errors' => true, 'timeout' => 10,
        'header' => implode("\r\n", array_merge(['Content-Type: application/x-www-form-urlencoded'], $headers)),
        'content' => $method === 'POST' ? http_build_query($fields) : '']]);
    $target = $method === 'GET' && $fields ? $url . '?' . http_build_query($fields) : $url;
    $stream = @fopen($target, 'r', false, $context);
    if ($stream === false) {
        return [0, '', null, ''];
    }
    $body = (string) stream_get_contents($stream);
    $status = 0;
    $type = '';
    foreach (stream_get_meta_data($stream)['wrapper_data'] ?? [] as $line) {
        if (is_string($line) && preg_match('/^HTTP\/\S+\s+([0-9]{3})/', $line, $m)) {
            $status = (int) $m[1];
        }
        if (is_string($line) && stripos($line, 'Content-Type:') === 0) {
            $type = trim(substr($line, 13));
        }
    }
    fclose($stream);
    $json = json_decode($body, true);
    return [$status, $body, is_array($json) ? $json : null, $type];
}

$ann = $key('a1a1a1a1a1a1a1a1', time() + 3600);

// The list, for everybody: released looks with a pack only
[$s, , $b] = call($url, 'GET', ['v' => '1']);
check('the list answers', $s === 200 && ($b['ok'] ?? null) === true, [$s, $b]);
$ids = array_column($b['looks'] ?? [], 'id');
check('only the released looks with their packs are listed', $ids === ['neon-night', 'ember'], $ids);
$first = ($b['looks'] ?? [[]])[0];
check('with its name, version, size, preview and Ko-fi item', ($first['name'] ?? '') === 'Neon Night' && ($first['version'] ?? 0) === 2
    && ($first['size'] ?? 0) === strlen($pack) && ($first['preview'] ?? false) === true && ($first['kofi'] ?? '') === '70827d3b8c', $first);
check('a Ko-fi item code in lower case', (($b['looks'] ?? [[], []])[1]['kofi'] ?? '') === '05630451b1', $b['looks'] ?? null);

// Previews, for everybody: only released ones
[$s, $raw, , $type] = call($url, 'GET', ['v' => '1', 'preview' => 'neon-night']);
check('a released preview is served as JPEG', $s === 200 && $type === 'image/jpeg' && strncmp($raw, "\xFF\xD8", 2) === 0, [$s, $type]);
[$s] = call($url, 'GET', ['v' => '1', 'preview' => 'later']);
check('not the preview of a look before its day', $s === 404, $s);
[$s] = call($url, 'GET', ['v' => '1', 'preview' => '../secret']);
check('no path in a preview', $s === 404, $s);

// More of a look for the shop: what is there of its other scenes, its ground, its alerts and its music, in order
check('the list says what more of a look there is to see and hear', ($first['shows'] ?? null) === ['lobby', 'brb', 'ground', 'music', 'sounds'], $first);
check('and nothing for a look without', !isset(($b['looks'] ?? [[], []])[1]['shows']), $b['looks'] ?? null);
check('a look made for a skin not its own names it', (($b['looks'] ?? [[], []])[1]['skin'] ?? '') === 'walnut' && !isset($first['skin']), $b['looks'] ?? null);
[$s, $raw, , $type] = call($url, 'GET', ['v' => '1', 'preview' => 'neon-night', 'show' => 'brb']);
check('a scene is served as JPEG', $s === 200 && $type === 'image/jpeg' && str_ends_with($raw, 'bbbb'), [$s, $type]);
[$s, $raw, , $type] = call($url, 'GET', ['v' => '1', 'preview' => 'neon-night', 'show' => 'music']);
check('the music as MP3', $s === 200 && $type === 'audio/mpeg' && strncmp($raw, 'ID3', 3) === 0, [$s, $type]);
[$s, $raw, , $type] = call($url, 'GET', ['v' => '1', 'preview' => 'neon-night', 'show' => 'sounds']);
check('its alerts\' sounds as MP3', $s === 200 && $type === 'audio/mpeg' && str_ends_with($raw, 'ssss'), [$s, $type]);
[$s] = call($url, 'GET', ['v' => '1', 'preview' => 'neon-night', 'show' => 'alerts']);
check('not a show that is not there', $s === 404, $s);
[$s] = call($url, 'GET', ['v' => '1', 'preview' => 'neon-night', 'show' => 'other']);
check('nor a file that is no show', $s === 404, $s);
[$s] = call($url, 'GET', ['v' => '1', 'preview' => 'neon-night', 'show' => '../secret']);
check('nor a path', $s === 404, $s);
[$s] = call($url, 'GET', ['v' => '1', 'preview' => 'later', 'show' => 'sounds']);
check('nor its alerts\' sounds before its day', $s === 404, $s);
[$s] = call($url, 'GET', ['v' => '1', 'preview' => 'later', 'show' => 'brb']);
check('nor more of a look before its day', $s === 404, $s);

// A pack: only for a valid supporter key
[$s, $raw, , $type] = call($url, 'POST', ['v' => '1', 'action' => 'get', 'id' => 'neon-night', 'key' => $ann]);
$stamped = '{"licensee":"a1a1a1a1a1a1a1a1",' . substr($pack, 1);
check('a supporter gets the pack, with the key\'s id in front', $s === 200 && $raw === $stamped && $type === 'application/octet-stream', [$s, $type, substr($raw, 0, 60)]);
$decoded = json_decode($raw, true);
check('the stamped pack is still a pack', is_array($decoded) && ($decoded['licensee'] ?? null) === 'a1a1a1a1a1a1a1a1'
    && ($decoded['psrptpack'] ?? null) === 1 && ($decoded['id'] ?? null) === 'neon-night');
[$s, , $b] = call($url, 'POST', ['v' => '1', 'action' => 'get', 'id' => 'neon-night']);
check('nobody without a key', $s === 403 && ($b['ok'] ?? null) === false, [$s, $b]);
foreach (['forged' => $key('a1a1a1a1a1a1a1a1', time() + 3600, sodium_crypto_sign_secretkey(sodium_crypto_sign_keypair())),
    'run out' => $key('a1a1a1a1a1a1a1a1', time() - 10), 'withdrawn' => $key('00000000000000ff', time() + 3600),
    'no key at all' => 'psrpt-s1.abc.def'] as $what => $bad) {
    [$s, $raw] = call($url, 'POST', ['v' => '1', 'action' => 'get', 'id' => 'neon-night', 'key' => $bad]);
    check("no pack for a key that is $what", $s === 403 && $raw !== $pack, [$s, $raw]);
}
[$s] = call($url, 'POST', ['v' => '1', 'action' => 'get', 'id' => 'later', 'key' => $ann]);
check('not a look before its day, not even for a supporter', $s === 404, $s);
[$s, $raw] = call($url, 'POST', ['v' => '1', 'action' => 'get', 'id' => '../secret', 'key' => $ann]);
check('no other file of the folder', $s === 404 && strpos($raw, 'not a look') === false, [$s, $raw]);
[$s] = call($url, 'POST', ['v' => '1', 'action' => 'list', 'key' => $ann]);
check('an unknown action', $s === 400, $s);

// The next look ahead of its day ("next" in the list): only its day, its hint and its tease, the
// soonest one after today with its pack and a hint; never anything that names it
check('no "next" while no look after today has a hint', !array_key_exists('next', call($url, 'GET', ['v' => '1'])[2] ?? []));
/** A PNG of w x h, with a text chunk in it when $text is given (as a picture tool may write one). */
$png = function (int $w, int $h, string $text = ''): string {
    $chunk = fn (string $type, string $data): string => pack('N', strlen($data)) . $type . $data . pack('N', crc32($type . $data));
    $rows = '';
    for ($y = 0; $y < $h; $y++) {
        $rows .= "\0";
        for ($x = 0; $x < $w; $x++) {
            $rows .= chr(40 + $x * 15) . chr(20 + $y * 25) . chr(200 - $x * 10);
        }
    }
    return "\x89PNG\r\n\x1a\n" . $chunk('IHDR', pack('NNCCCCC', $w, $h, 8, 2, 0, 0, 0))
        . ($text !== '' ? $chunk('tEXt', "Title\0" . $text) : '') . $chunk('IDAT', (string) gzcompress($rows)) . $chunk('IEND', '');
};
$day = fn (int $days): string => gmdate('Y-m-d', time() + $days * 86400);
$plain_looks = (string) file_get_contents($work . '/looks/looks.json');
$hidden = ['id' => 'sky-balloons', 'name' => 'Sky Balloons', 'kofi' => 'f00dcafe42'];
$hidden_pack = json_encode(['psrptpack' => 1, 'id' => 'sky-balloons', 'name' => 'Sky Balloons', 'files' => []]);
$hidden_pack .= str_repeat(' ', 4321 - strlen($hidden_pack));
file_put_contents($work . '/looks/sky-balloons.psrptpack', $hidden_pack);
file_put_contents($work . '/looks/sky-balloons.jpg', "\xFF\xD8\xFF\xE0" . str_repeat('y', 100));
file_put_contents($work . '/looks/sky-balloons-tease.png', $png(12, 7, 'Sky Balloons, sky-balloons, f00dcafe42'));
foreach (['no-hint', 'no-pack-yet', 'today-look', 'past-look'] as $other) {
    if ($other !== 'no-pack-yet') {
        file_put_contents($work . "/looks/$other.psrptpack", json_encode(['psrptpack' => 1, 'id' => $other, 'files' => []]));
    }
    file_put_contents($work . "/looks/$other-tease.png", $png(12, 7));
}
$hint = 'Paper, string and a windy hill.';
$set_next = function (array $changes = []) use ($work, $day, $hint): void {
    $looks = [
        ['id' => 'neon-night', 'name' => 'Neon Night', 'version' => 2, 'from' => '2020-01-01', 'kofi' => '70827d3b8c', 'hint' => 'Released long ago.'],
        ['id' => 'ember', 'name' => 'Ember', 'kofi' => '05630451B1', 'accent' => '#FF7A1A', 'upright' => ['x' => 0.61, 'top' => true, 'more' => 'no']],
        ['id' => 'later', 'name' => 'Later', 'from' => $day(40), 'hint' => 'Further off still.'],
        ['id' => 'no-pack-yet', 'name' => 'No Pack Yet', 'from' => $day(1), 'hint' => 'Its pack is not there.'],
        ['id' => 'no-hint', 'name' => 'No Hint', 'from' => $day(2)],
        ['id' => 'sky-balloons', 'name' => 'Sky Balloons', 'version' => 7, 'from' => $day(6), 'kofi' => 'f00dcafe42', 'hint' => $hint, 'accent' => '#ab12cd', 'upright' => ['x' => 0.123]],
        ['id' => 'today-look', 'name' => 'Today Look', 'from' => gmdate('Y-m-d'), 'hint' => 'Out today.', 'accent' => 'orange', 'upright' => ['x' => '0.5']],
        ['id' => 'past-look', 'name' => 'Past Look', 'from' => $day(-3), 'hint' => 'Out three days ago.'],
    ];
    foreach ($looks as &$look) {
        $look = array_merge($look, $changes[$look['id']] ?? []);
        $look = array_filter($look, fn ($v) => $v !== null);
    }
    unset($look);
    file_put_contents($work . '/looks/looks.json', json_encode(['looks' => $looks]));
};
/** The list with its raw text and its headers. */
$list = function () use ($url): array {
    $stream = @fopen($url . '?v=1', 'r', false, stream_context_create(['http' => ['ignore_errors' => true, 'timeout' => 10]]));
    if ($stream === false) {
        return [null, '', ''];
    }
    $raw = (string) stream_get_contents($stream);
    $headers = implode("\n", array_filter(stream_get_meta_data($stream)['wrapper_data'] ?? [], 'is_string'));
    fclose($stream);
    $json = json_decode($raw, true);
    return [is_array($json) ? $json : null, $raw, $headers];
};
$set_next();
[$b, $raw, $headers] = $list();
$next = $b['next'] ?? null;
check('"next" is the soonest look after today with its pack and a hint', is_array($next) && ($next['from'] ?? '') === $day(6) && ($next['hint'] ?? '') === $hint, $next);
check('"next" has its day, its hint and its tease, nothing else', is_array($next) && array_keys($next) === ['from', 'hint', 'tease'], $next);
$tease = base64_decode((string) ($next['tease'] ?? ''), true);
$size = is_string($tease) ? @getimagesizefromstring($tease) : false;
check('the tease is the PNG of 12 x 7', is_array($size) && $size[0] === 12 && $size[1] === 7 && $size[2] === IMAGETYPE_PNG, $size);
$leaks = [];
foreach (['the id' => 'sky-balloons', 'the name' => 'sky balloons', 'the name run together' => 'skyballoons', 'the Ko-fi item' => 'f00dcafe42',
    'its preview' => 'preview=sky', 'its size' => '4321'] as $what => $needle) {
    foreach (['the answer' => $raw, 'the headers' => $headers, 'the tease' => (string) $tease] as $where => $text) {
        if (stripos($text, $needle) !== false || stripos(str_replace(['-', ' '], '', $text), str_replace(['-', ' '], '', $needle)) !== false) {
            $leaks[] = "$what in $where";
        }
    }
}
check('nothing of the next look leaks: no id, name, Ko-fi item, preview or size, in the answer, its headers or the tease', $leaks === [], $leaks);
check('no version, size, name, id or Ko-fi field in "next"', !array_intersect(array_keys((array) $next), ['id', 'name', 'version', 'size', 'kofi', 'preview', 'shopUrl']), $next);
check('the tease goes without the text written into the file', is_string($tease) && strpos($tease, 'tEXt') === false && strlen($tease) < filesize($work . '/looks/sky-balloons-tease.png'), strlen((string) $tease));
$by_id = array_column($b['looks'] ?? [], null, 'id');
check('a released look carries its accent colour, in lower case, for its card in the app', (($by_id['ember']['colors'] ?? [])['accent'] ?? '') === '#ff7a1a', $by_id['ember'] ?? null);
check('a released look says which part of its picture stands upright', ($by_id['ember']['upright'] ?? null) === ['x' => 0.61, 'top' => true], $by_id['ember'] ?? null);
check('an upright part that is no number is left out, and the next look\'s goes nowhere before its day', !isset($by_id['today-look']['upright']) && strpos($raw, '0.123') === false, $by_id['today-look'] ?? null);
check('an accent that is not #rrggbb is left out', !isset($by_id['today-look']['colors']), $by_id['today-look'] ?? null);
check('the next look\'s accent goes nowhere before its day', stripos($raw, 'ab12cd') === false && !isset(((array) $next)['colors']), $next);
$ids = array_column($b['looks'] ?? [], 'id');
check('the list itself still has only the released looks', $ids === ['neon-night', 'ember', 'today-look', 'past-look'], $ids);
check('a released look is never "next", hint or not', !in_array($next['from'] ?? '', [gmdate('Y-m-d'), $day(-3), '2020-01-01'], true));
[$s, , $bb] = call($url, 'POST', ['v' => '1', 'action' => 'get', 'id' => 'sky-balloons', 'key' => $ann]);
check('its pack stays "no such look" until its day', $s === 404 && ($bb['error'] ?? '') === 'no such look', [$s, $bb]);
[$s] = call($url, 'GET', ['v' => '1', 'preview' => 'sky-balloons']);
check('and its preview too', $s === 404, $s);

// The tease left out, "next" still there: none, too heavy, too large, not a PNG, broken
$tease_cases = ['missing' => null, 'larger than 2 KB' => $png(12, 7, str_repeat('x', 2100)), '13 wide' => $png(13, 7), '8 high' => $png(12, 8),
    'a JPEG' => "\xFF\xD8\xFF\xE0" . str_repeat('z', 200), 'broken' => substr($png(12, 7), 0, -6) . 'XXXXXX'];
foreach ($tease_cases as $what => $bytes) {
    @unlink($work . '/looks/sky-balloons-tease.png');
    if ($bytes !== null) {
        file_put_contents($work . '/looks/sky-balloons-tease.png', $bytes);
    }
    $next = $list()[0]['next'] ?? null;
    check("no tease when it is $what, the rest of \"next\" still there", is_array($next) && !array_key_exists('tease', $next)
        && ($next['from'] ?? '') === $day(6) && ($next['hint'] ?? '') === $hint, $next);
}
file_put_contents($work . '/looks/sky-balloons-tease.png', $png(4, 3));
$next = $list()[0]['next'] ?? null;
check('a smaller tease is fine', is_array($next) && is_array(@getimagesizefromstring((string) base64_decode((string) ($next['tease'] ?? ''), true))), $next);

// A hint that names its look, runs over 80 characters or over a line is no hint: the next one with a hint
foreach (['names the look' => 'Sky balloons over a windy hill.', 'runs the name together' => 'Skyballoons over a windy hill.',
    'names the id' => 'See you at sky-balloons!', 'is too long' => str_repeat('a', 81), 'has two lines' => "Paper and string.\nA windy hill.",
    'is not text' => ['Paper'], 'is empty' => '   '] as $what => $bad) {
    $set_next(['sky-balloons' => ['hint' => $bad]]);
    $next = $list()[0]['next'] ?? null;
    check("a hint that $what is no hint", ($next['from'] ?? '') === $day(40) && ($next['hint'] ?? '') === 'Further off still.', $next);
}
$set_next(['sky-balloons' => ['hint' => str_repeat('é', 80)]]);
check('80 characters are fine, whatever their bytes', (($list()[0]['next'] ?? [])['from'] ?? '') === $day(6));
$set_next(['sky-balloons' => ['hint' => 'Remember the embers.'], 'ember' => ['from' => $day(3), 'hint' => 'Remember the night.']]);
check('a word that only contains the name is fine', (($list()[0]['next'] ?? [])['from'] ?? '') === $day(3));

// No hint anywhere after today: no "next" at all; the look of today is listed, never "next"
$set_next(['sky-balloons' => ['hint' => null], 'later' => ['hint' => null], 'no-pack-yet' => ['hint' => null]]);
[$b, $raw] = $list();
check('no "next" without a hint, nothing of the hidden ones in the answer', is_array($b) && !array_key_exists('next', $b)
    && stripos($raw, 'sky') === false && stripos($raw, 'later') === false && stripos($raw, 'no-hint') === false, $raw);
$set_next(['sky-balloons' => ['from' => gmdate('Y-m-d')]]);
[$b] = $list();
check('on its day a look is listed, and "next" is the one after it', in_array('sky-balloons', array_column($b['looks'] ?? [], 'id'), true)
    && (($b['next'] ?? [])['from'] ?? '') === $day(40), $b['next'] ?? null);
file_put_contents($work . '/looks/looks.json', $plain_looks);
foreach (['sky-balloons', 'no-hint', 'today-look', 'past-look'] as $other) {
    @unlink($work . "/looks/$other.psrptpack");
}
foreach (['sky-balloons', 'no-hint', 'no-pack-yet', 'today-look', 'past-look'] as $other) {
    @unlink($work . "/looks/$other-tease.png");
}
@unlink($work . '/looks/sky-balloons.jpg');

// The day's limit per key: 3 here, the first fetch above counts, refusals do not
[$s] = call($url, 'POST', ['v' => '1', 'action' => 'get', 'id' => 'neon-night', 'key' => $ann]);
check('a second fetch', $s === 200, $s);
[$s] = call($url, 'POST', ['v' => '1', 'action' => 'get', 'id' => 'neon-night', 'key' => $ann]);
check('a third fetch', $s === 200, $s);
[$s, , $b] = call($url, 'POST', ['v' => '1', 'action' => 'get', 'id' => 'neon-night', 'key' => $ann]);
check('the fourth is over the day\'s limit', $s === 429 && ($b['ok'] ?? null) === false, [$s, $b]);
$ben = $key('b2b2b2b2b2b2b2b2', time() + 3600);
[$s, $raw] = call($url, 'POST', ['v' => '1', 'action' => 'get', 'id' => 'neon-night', 'key' => $ben]);
check('another key has its own limit and its own stamp', $s === 200 && strpos($raw, '{"licensee":"b2b2b2b2b2b2b2b2",') === 0, $s);
$names = implode(' ', array_map('basename', glob($work . '/looks/counts/*/*') ?: []));
check('the counts name no key id', $names !== '' && strpos($names, 'a1a1a1a1a1a1a1a1') === false && strpos($names, 'b2b2b2b2b2b2b2b2') === false, $names);

// Codes of looks bought on Ko-fi, made with the file's command, as the operator makes one by hand
// (the shop's webhook on the project's website makes them with the same function)
$cli = function (array $args) use ($work): array {
    $process = proc_open(array_merge([PHP_BINARY, '-d', 'display_errors=stderr', '-d', 'error_reporting=-1', $work . '/site/psrpt_looks.php'], $args),
        [0 => ['file', '/dev/null', 'r'], 1 => ['pipe', 'w'], 2 => ['pipe', 'w']], $pipes, null, ['PSRPT_LOOKS_DIR' => '', 'PSRPT_LOOKS_CODES_DIR' => ''] + getenv());
    $out = (string) stream_get_contents($pipes[1]);
    $err = (string) stream_get_contents($pipes[2]);
    fclose($pipes[1]);
    fclose($pipes[2]);
    return [proc_close($process), $out, $err];
};
$code_re = '/^[2-9A-HJ-NP-Z]{4}-[2-9A-HJ-NP-Z]{4}-[2-9A-HJ-NP-Z]{4}-[2-9A-HJ-NP-Z]{4}$/m';
$order_stamp = fn (string $order): string => 'o-' . substr(hash('sha256', hash('sha256', $order)), 0, 16);
[$st, $out, $err] = $cli(['issue', 'kofi-order-0001', 'neon-night']);
check('the operator issues a code for a look', $st === 0 && preg_match($code_re, $out, $m) === 1, [$st, $out, $err]);
$code = $m[0] ?? '';
check('and learns what its packs will name', strpos($out, $order_stamp('kofi-order-0001')) !== false, $out);
[$st, $out2] = $cli(['issue', 'kofi-order-0002', 'neon-night', 'ember', 'ember']);
check('one code for several looks', $st === 0 && preg_match($code_re, $out2, $m) === 1, [$st, $out2]);
$code2 = $m[0] ?? '';
[$st, , $err] = $cli(['issue', 'kofi-order-0003', 'no-such-look']);
check('no code for a look looks.json does not have', $st === 1 && strpos($err, 'no-such-look') !== false, [$st, $err]);
[$st] = $cli(['issue']);
check('the command says how it is used', $st === 2, $st);
[$st, $out] = $cli(['find', $order_stamp('kofi-order-0001')]);
check('a stamp leads to its code', $st === 0 && substr_count($out, '.json') === 1 && strpos($out, 'neon-night') !== false, $out);
[$st, $out] = $cli(['find', 'kofi-order-0002']);
check('so does the order', $st === 0 && strpos($out, 'neon-night, ember') !== false, $out);
[$st] = $cli(['find', 'o-0000000000000000']);
check('an unknown stamp leads nowhere', $st === 1, $st);

// Another file of the project's own uses the functions alone
$lib = proc_open([PHP_BINARY, '-r', 'define("PSRPT_LOOKS_LIBRARY", true); require $argv[1]; echo function_exists("psrpt_looks_code_create") && function_exists("psrpt_looks_list") ? "functions" : "none";',
    $work . '/site/psrpt_looks.php'], [0 => ['file', '/dev/null', 'r'], 1 => ['pipe', 'w'], 2 => ['pipe', 'w']], $pipes);
$said = (string) stream_get_contents($pipes[1]) . (string) stream_get_contents($pipes[2]);
fclose($pipes[1]);
fclose($pipes[2]);
proc_close($lib);
check('as a library it only defines its functions', $said === 'functions', $said);

// Without the setting a code works on six installations: ControlTogether and CryptoPad on three computers
$lib = proc_open([PHP_BINARY, '-r', 'define("PSRPT_LOOKS_LIBRARY", true); require $argv[1]; echo PSRPT_LOOKS_OWNERS_PER_CODE;',
    $work . '/site/psrpt_looks.php'], [0 => ['file', '/dev/null', 'r'], 1 => ['pipe', 'w'], 2 => ['pipe', 'w']], $pipes);
$said = (string) stream_get_contents($pipes[1]) . (string) stream_get_contents($pipes[2]);
fclose($pipes[1]);
fclose($pipes[2]);
proc_close($lib);
check('a code takes six installations unless the server says otherwise', $said === '6', $said);

// Redeeming binds the code to an installation (its owner token), up to three of them
$tokens = array_map(fn () => $b64(random_bytes(32)), range(0, 4));
$redeem = fn (string $code, string $owner) => call($url, 'POST', ['v' => '1', 'action' => 'redeem', 'code' => $code, 'owner' => $owner]);
[$s, , $b] = $redeem(strtolower(str_replace('-', ' ', $code)), $tokens[0]);
check('a code redeems, typed in any case and with spaces, and says its looks', $s === 200 && ($b['looks'] ?? null) === ['neon-night'], [$s, $b]);
[$s, , $b] = $redeem($code, $tokens[0]);
check('the same installation again', $s === 200 && ($b['looks'] ?? null) === ['neon-night'], [$s, $b]);
[$s] = $redeem($code, $tokens[1]);
[$s2] = $redeem($code, $tokens[2]);
check('a second and a third installation', $s === 200 && $s2 === 200, [$s, $s2]);
[$s, , $b] = $redeem($code, $tokens[3]);
check('a fourth is refused', $s === 403 && ($b['ok'] ?? null) === false, [$s, $b]);
[$s] = $redeem($code, $tokens[0]);
check('one of the three still may', $s === 200, $s);
[$s, , $b] = $redeem($code2, $tokens[3]);
check('the fourth redeems a code of its own', $s === 200 && ($b['looks'] ?? null) === ['neon-night', 'ember'], [$s, $b]);

// Unknown and malformed codes, and no token
foreach (['an unknown code' => ['ZZZZ-ZZZZ-ZZZZ-ZZZZ', 404], 'too short' => ['ABCD-EFGH', 400], 'with I and O' => ['ABCD-EFGH-IJKL-MNOP', 400],
    'empty' => ['', 400], 'far too long' => [str_repeat('A', 100), 400]] as $what => [$bad, $status]) {
    [$s, , $b] = $redeem($bad, $tokens[4]);
    check("no looks for a code that is $what", $s === $status && ($b['ok'] ?? null) === false && !isset($b['looks']), [$s, $b]);
}
foreach (['no token' => '', 'a short token' => 'abc', 'a token that is not base64url' => str_repeat('*', 43)] as $what => $bad) {
    [$s] = $redeem($code2, $bad);
    check("no redeeming with $what", $s === 400, $s);
}

// A pack for an installation: only a look its codes cover, stamped with the code's order
$own = fn (string $id, string $owner) => call($url, 'POST', ['v' => '1', 'action' => 'get', 'id' => $id, 'owner' => $owner]);
[$s, $raw, , $type] = $own('neon-night', $tokens[0]);
check('an installation gets the look its code covers, with the order\'s stamp in front',
    $s === 200 && $type === 'application/octet-stream' && $raw === '{"licensee":"' . $order_stamp('kofi-order-0001') . '",' . substr($pack, 1), [$s, $type, substr($raw, 0, 60)]);
check('the stamped pack is still a pack', (json_decode($raw, true)['id'] ?? null) === 'neon-night');
[$s, , $b] = $own('ember', $tokens[0]);
check('not a look its code does not cover', $s === 403 && ($b['ok'] ?? null) === false, [$s, $b]);
[$s, $raw] = $own('ember', $tokens[3]);
check('the other code covers it, with its own order', $s === 200 && strpos($raw, '{"licensee":"' . $order_stamp('kofi-order-0002') . '",') === 0, [$s, substr($raw, 0, 60)]);
[$s] = $own('neon-night', $tokens[4]);
check('nothing for an installation without a code', $s === 403, $s);
[$s] = $own('neon-night', 'abc');
check('nothing for a malformed token', $s === 403, $s);
[$s] = $own('later', $tokens[0]);
check('not a look before its day', $s === 404, $s);
// The day's limit counts per installation, as per key (3 here; one fetched above)
[$s] = $own('neon-night', $tokens[0]);
[$s2] = $own('neon-night', $tokens[0]);
[$s3, , $b] = $own('neon-night', $tokens[0]);
check('an installation has the day\'s limit too', $s === 200 && $s2 === 200 && $s3 === 429 && ($b['ok'] ?? null) === false, [$s, $s2, $s3, $b]);
[$s] = $own('neon-night', $tokens[1]);
check('another installation of the same code has its own', $s === 200, $s);
// Deleting a code's file withdraws it
[, $found] = $cli(['find', 'kofi-order-0001']);
@unlink(trim(strtok($found, "\n")));
[$s] = $own('neon-night', $tokens[2]);
[$s2, , $b] = $redeem($code, $tokens[2]);
check('a withdrawn code gets nothing any more', $s === 403 && $s2 === 404, [$s, $s2, $b]);

// Nothing personal in the codes folder: no code, no token, no order id
$kept = '';
$codes_files = array_merge(glob($work . '/looks/codes/*') ?: [], glob($work . '/looks/codes/owners/*') ?: []);
foreach (array_filter($codes_files, 'is_file') as $f) {
    $kept .= basename($f) . "\n" . file_get_contents($f) . "\n";
}
check('the codes folder keeps hashes only', $kept !== '' && strpos($kept, 'kofi-order-') === false
    && strpos(strtoupper($kept), str_replace('-', '', $code2)) === false && strpos($kept, $code2) === false
    && array_filter($tokens, fn ($t) => strpos($kept, $t) !== false) === [], $kept);
check('and is never served', is_file($work . '/looks/codes/.htaccess'));

// Memberships: supporter keys from a pool the project signed ahead (supporter-keys pool), as the shop's
// webhook on the project's website pays them with the file's functions
$lib = function (string $php, array $in = []) use ($work): array {
    $process = proc_open([PHP_BINARY, '-d', 'display_errors=stderr', '-d', 'error_reporting=-1', '-r',
        'define("PSRPT_LOOKS_LIBRARY", true); require $argv[1]; $codes = psrpt_looks_codes_dir(psrpt_looks_setting("PSRPT_LOOKS_DIR", PSRPT_LOOKS_DIR));'
        . ' $in = json_decode((string) stream_get_contents(STDIN), true); echo json_encode((function () use ($codes, $in) { ' . $php . ' })());',
        $work . '/site/psrpt_looks.php'], [0 => ['pipe', 'r'], 1 => ['pipe', 'w'], 2 => ['pipe', 'w']], $pipes, null,
        ['PSRPT_LOOKS_DIR' => '', 'PSRPT_LOOKS_CODES_DIR' => '', 'PSRPT_SUPPORTER_POOL' => ''] + getenv());
    fwrite($pipes[0], (string) json_encode($in));
    fclose($pipes[0]);
    $out = (string) stream_get_contents($pipes[1]);
    $err = (string) stream_get_contents($pipes[2]);
    fclose($pipes[1]);
    fclose($pipes[2]);
    proc_close($process);
    return [json_decode($out, true), $err];
};
$month0 = (int) gmdate('Y') * 12 + (int) gmdate('n') - 1;
$expiry = fn (int $m): int => gmmktime(0, 0, 0, ($m + 1) % 12 + 1, 8, intdiv($m + 1, 12));
// The pool as supporter-keys writes it: for every id one key per month, each running until the 8th of the next month
$pool_text = function (array $ids, int $months) use ($key, $month0, $expiry): string {
    $out = "# ControlTogether supporter keys signed ahead for the shop (test)\n";
    foreach ($ids as $id) {
        for ($m = $month0 - 1; $m < $month0 + $months; $m++) {
            $out .= $id . ' ' . sprintf('%04d-%02d', intdiv($m, 12), $m % 12 + 1) . ' ' . $expiry($m) . ' ' . $key($id, $expiry($m)) . "\n";
        }
    }
    return $out;
};
$soonest = function (string $id, int $until) use ($month0, $expiry, $key): array {
    for ($m = $month0 - 1; $expiry($m) < $until; $m++) {
    }
    return [$expiry($m), $key($id, $expiry($m))];
};
$key_of = function (string $text): ?array {
    $parts = explode('.', $text);
    $payload = count($parts) === 3 ? base64_decode(strtr($parts[1], '-_', '+/'), true) : false;
    return is_string($payload) ? json_decode($payload, true) : null;
};
$pool_ids = array_map(fn () => bin2hex(random_bytes(8)), range(1, 6));
file_put_contents($work . '/looks/codes/pool.txt', $pool_text($pool_ids, 3));
$members = array_map(fn ($n) => hash('sha256', "a keyed hash of buyer $n's address"), range(0, 7));
$pay = fn (int $m, string $tier, int $want, int $days, int $at = 0) => $lib('return psrpt_looks_member_pay($codes, $in[0], $in[1], $in[2], $in[3], $in[4], $in[5] ?: time());',
    [$members[$m], hash('sha256', "a keyed hash of buyer $m's Ko-fi name"), $tier, $want, $days, $at])[0];
$member_code = fn (int $m, array $looks = []) => $lib('return psrpt_looks_code_create($codes, $in[1], "kofi-member-" . $in[0], $in[0]);', [$members[$m], $looks])[0];
$renew = fn (string $owner) => call($url, 'POST', ['v' => '1', 'action' => 'renew', 'owner' => $owner]);
$who = array_map(fn () => $b64(random_bytes(32)), range(0, 15));

// A first payment: a membership with one id of the pool, paid for 31 days
$paid = $pay(0, 'Supporter', 1, 31);
$id1 = $paid['record']['places'][0]['id'] ?? '';
check('a first payment makes a membership with one id of the pool', ($paid['new'] ?? null) === true && in_array($id1, $pool_ids, true)
    && abs(($paid['record']['until'] ?? 0) - (time() + 31 * 86400)) < 60, $paid);
$until1 = (int) ($paid['record']['until'] ?? 0);
$c1 = $member_code(0, ['neon-night']);
[$s, , $b] = $redeem($c1, $who[0]);
[$exp1, $key1] = $soonest($id1, $until1);
check('the code redeems its look and the key of the month that covers the paid time', $s === 200 && ($b['looks'] ?? null) === ['neon-night']
    && ($b['member'] ?? '') === 'active' && ($b['key'] ?? '') === $key1 && ($b['until'] ?? 0) === $until1 && $exp1 >= $until1 && $exp1 - $until1 < 40 * 86400, [$s, $b]);
check('a key of that id', ($key_of($b['key'] ?? '')['id'] ?? '') === $id1);
[$s1, , $b1] = $redeem($c1, $who[1]);
[$s2, , $b2] = $redeem($c1, $who[2]);
[$s3, , $b3] = $redeem($c1, $who[3]);
check('two more installations share the id, a fourth gets nothing', $s1 === 200 && $s2 === 200 && ($b1['key'] ?? '') === $key1 && ($b2['key'] ?? '') === $key1 && $s3 === 403, [$s3, $b3]);
[$s, , $b] = $renew($who[0]);
check('renewing answers the same key while the paid time is the same', $s === 200 && ($b['member'] ?? '') === 'active' && ($b['key'] ?? '') === $key1, [$s, $b]);
[$s] = $renew($who[9]);
[$s2] = $renew('not-a-token');
check('no membership for an installation without one, nor for a malformed token', $s === 404 && $s2 === 400, [$s, $s2]);
// A renewal: 31 days more, the next month's key, no new id
$paid = $pay(0, 'Supporter', 1, 31);
[$exp2, $key2] = $soonest($id1, $until1 + 31 * 86400);
[$s, , $b] = $renew($who[1]);
check('a renewal extends the paid time and the key follows', ($paid['new'] ?? null) === false && ($paid['record']['until'] ?? 0) === $until1 + 31 * 86400
    && count($paid['record']['places'] ?? []) === 1 && ($b['key'] ?? '') === $key2 && $exp2 > $exp1, [$paid, $b]);

// A venue: four ids, one installation each
$paid = $pay(1, 'Venue', 4, 31);
$venue_ids = array_column($paid['record']['places'] ?? [], 'id');
check('a venue gets four ids', count(array_unique(array_filter($venue_ids))) === 4, $paid);
$cv = $member_code(1);
$got = [];
foreach (range(4, 7) as $i) {
    [$s, , $b] = $redeem($cv, $who[$i]);
    $got[] = $key_of($b['key'] ?? '')['id'] ?? '';
}
[$s, , $b] = $redeem($cv, $who[8]);
check('each of four installations gets an id of its own, a fifth gets nothing', count(array_unique($got)) === 4 && array_diff($got, $venue_ids) === [] && $s === 403, [$got, $s, $b]);
// Down to one place: the others keep their id until their paid time runs out, then share the one id
$paid = $pay(1, 'Supporter', 1, 31);
check('a lower tier keeps the extra ids until their time runs out', count($paid['record']['places'] ?? []) === 4, $paid);
[$later] = $lib('return [psrpt_looks_member_key($codes, $in[0], $in[1], true, time() + 40 * 86400), psrpt_looks_member_read($codes, $in[0])];',
    [$members[1], hash('sha256', $who[6])]);
check('then they go, and the installation shares the one id that is left', count($later[1]['places'] ?? []) === 1
    && ($later[0]['member'] ?? '') === 'active' && ($key_of($later[0]['key'] ?? '')['id'] ?? '') === $venue_ids[0], $later);

// A membership whose paid time ran out: no key, and the app keeps its own
$pay(2, 'Supporter', 1, 31, time() - 60 * 86400);
$cl = $member_code(2);
[$s, , $b] = $redeem($cl, $who[10]);
[$s2, , $b2] = $renew($who[10]);
check('a lapsed membership redeems to "ended" and renews to "ended", without a key', $s === 200 && ($b['member'] ?? '') === 'ended' && !isset($b['key'])
    && $s2 === 200 && ($b2['member'] ?? '') === 'ended' && !isset($b2['key']), [$b, $b2]);

// The pool runs dry: the membership waits, and gets its id once the pool has more
$paid = $pay(3, 'Supporter', 1, 31);
$cw = $member_code(3);
[$s, , $b] = $redeem($cw, $who[11]);
[$state] = $lib('return psrpt_looks_pool_state($codes);');
check('without a free id a membership waits', ($paid['waiting'] ?? 0) === 1 && ($b['member'] ?? '') === 'waiting' && ($state['free'] ?? -1) === 0 && ($state['waiting'] ?? 0) === 1, [$paid, $b, $state]);
$more = [bin2hex(random_bytes(8)), bin2hex(random_bytes(8)), bin2hex(random_bytes(8))];
file_put_contents($work . '/looks/codes/pool.txt', $pool_text(array_merge($pool_ids, $more), 3));
[$s, , $b] = $renew($who[11]);
check('a bigger pool gives it its id at the next renewal', $s === 200 && ($b['member'] ?? '') === 'active' && in_array($key_of($b['key'] ?? '')['id'] ?? '', $more, true), [$s, $b]);
// Paid beyond the pool's last month: the last key there is, and the operator is told
$pay(4, 'Supporter', 1, 365);
$cs = $member_code(4);
[$s, , $b] = $redeem($cs, $who[12]);
[$state] = $lib('return psrpt_looks_pool_state($codes);');
check('paid beyond the pool: its last key, and the pool says it is short', ($b['member'] ?? '') === 'active'
    && ($key_of($b['key'] ?? '')['exp'] ?? 0) === $expiry($month0 + 2) && ($state['short'] ?? false) === true, [$b, $state]);
file_put_contents($work . '/looks/codes/pool.txt', $pool_text(array_merge($pool_ids, $more), 15));
[$state] = $lib('return psrpt_looks_pool_state($codes);');
[$s, , $b] = $renew($who[12]);
check('once the pool reaches further the mark goes, and the key covers the year', ($state['short'] ?? true) === false
    && ($key_of($b['key'] ?? '')['exp'] ?? 0) >= time() + 365 * 86400, [$state, $b]);

// The operator: the pool, a membership by its id, ending one (its ids go into the withdrawn list)
[$st, $out] = $cli(['pool']);
check('"pool" says how many ids are left and how far they reach', $st === 0 && strpos($out, '9 ids, 1 never given') !== false, $out);
[$st, $out] = $cli(['member', $id1]);
check('"member" shows the membership of an id', $st === 0 && strpos($out, 'Supporter, 1 place(s)') !== false && strpos($out, $id1) !== false, $out);
[$st, $out] = $cli(['revoke', $id1]);
[$s, , $b] = $renew($who[0]);
check('"revoke" ends it and withdraws its id', $st === 0 && strpos((string) file_get_contents($work . '/revoked.txt'), $id1) !== false
    && ($b['member'] ?? '') === 'ended' && !isset($b['key']), [$st, $out, $b]);
check('an id is never given twice', count(file($work . '/looks/codes/pool-used.txt', FILE_IGNORE_NEW_LINES | FILE_SKIP_EMPTY_LINES)) === 8
    && count(array_unique(file($work . '/looks/codes/pool-used.txt', FILE_IGNORE_NEW_LINES | FILE_SKIP_EMPTY_LINES))) === 8);

// Nothing personal: names are keyed hashes, places hold ids and hashes of tokens
$kept = implode("\n", array_map('file_get_contents', glob($work . '/looks/codes/members/*.json') ?: []));
check('the memberships keep hashes only', $kept !== '' && strpos($kept, 'buyer') === false && array_filter($who, fn ($t) => strpos($kept, $t) !== false) === [], $kept);
// 90 days after the paid time a membership is forgotten; a returning buyer then gets a new id, never an old one
[$gone] = $lib('return psrpt_looks_members_sweep($codes, time() + 600 * 86400);');
$paid = $pay(0, 'Supporter', 1, 31);
check('90 days after its paid time a membership is forgotten', $gone === 5 && glob($work . '/looks/codes/members/*.json') !== false
    && count(glob($work . '/looks/codes/members/*.json')) === 1 && ($paid['new'] ?? null) === true, [$gone, $paid]);
check('the returning buyer gets the one id never given, not the old one', ($paid['record']['places'][0]['id'] ?? '') !== $id1
    && in_array($paid['record']['places'][0]['id'] ?? '', $more, true), $paid);
// After a restore the ledger misses the ids given since the backup: the next ones in the file are passed over
$last = [bin2hex(random_bytes(8)), bin2hex(random_bytes(8))];
file_put_contents($work . '/looks/codes/pool.txt', $pool_text($last, 3), FILE_APPEND);
[$st, $out] = $cli(['pool', 'skip', '1']);
$paid = $pay(5, 'Supporter', 1, 31);
check('"pool skip" passes over the next ids, in the file\'s order', $st === 0 && strpos($out, '1 ids passed over') !== false
    && ($paid['record']['places'][0]['id'] ?? '') === $last[1], [$out, $paid]);
$year = $pay(6, 'Supporter', 1, 365);
check('a membership notes how many days its last payment was for: a month, a year', ($paid['record']['period'] ?? 0) === 31
    && ($year['record']['period'] ?? 0) === 365, [$paid, $year]);

// The withdrawn ids: changed in one place, under a lock, a whole new file moved into place; other lines
// stay; the day each id was added noted beside it (the website's admin panel shows it)
$dates = (string) @file_get_contents($work . '/revoked.txt.dates');
check('"revoke" notes the day it withdrew the id', strpos($dates, $id1 . ' ' . gmdate('Y-m-d') . "\n") !== false, $dates);
[$revoked_ids] = $lib('return psrpt_looks_revoked($in[0]);', [$work . '/revoked.txt']);
check('the withdrawn ids in the file\'s order, with their days where known', $revoked_ids === ['00000000000000ff' => '', $id1 => gmdate('Y-m-d')], $revoked_ids);
file_put_contents($work . '/revoked.txt', "# withdrawn by hand\n", FILE_APPEND);
[$ok] = $lib('return psrpt_looks_revoked_change($in[0], ["c3c3c3c3c3c3c3c3", "c3c3c3c3c3c3c3c3", "not an id", $in[1]], ["00000000000000ff"], time());', [$work . '/revoked.txt', $id1]);
$text = (string) file_get_contents($work . '/revoked.txt');
check('ids added once, one taken out, the other lines as they were', $ok === true && $text === $id1 . "\n# withdrawn by hand\nc3c3c3c3c3c3c3c3\n", $text);
[$revoked_ids] = $lib('return psrpt_looks_revoked($in[0]);', [$work . '/revoked.txt']);
check('a new id with today, the one taken out without its day', $revoked_ids === [$id1 => gmdate('Y-m-d'), 'c3c3c3c3c3c3c3c3' => gmdate('Y-m-d')]
    && strpos((string) file_get_contents($work . '/revoked.txt.dates'), '00000000000000ff') === false, $revoked_ids);
[$s] = call($url, 'POST', ['v' => '1', 'action' => 'get', 'id' => 'neon-night', 'key' => $key('00000000000000ff', time() + 3600)]);
[$s2] = call($url, 'POST', ['v' => '1', 'action' => 'get', 'id' => 'neon-night', 'key' => $key('c3c3c3c3c3c3c3c3', time() + 3600)]);
check('the server reads the changed list at once', $s === 200 && $s2 === 403, [$s, $s2]);
[$none] = $lib('return [psrpt_looks_revoked_change("", ["c3c3c3c3c3c3c3c3"], [], time()), psrpt_looks_revoked("")];');
check('no file of withdrawn ids: nothing to change or read', $none === [false, []], $none);
check('no half-written file left beside it', glob($work . '/revoked.txt.*.tmp') === [], glob($work . '/*'));

// The downloads: clearing a day's counts (the days before yesterday) keeps its sums - packs, keys and
// installations, those at the day's limit (3 here) - and nothing that names a key
$old = gmdate('Y-m-d', time() - 5 * 86400);
mkdir($work . '/looks/counts/' . $old, 0700, true);
file_put_contents($work . '/looks/counts/' . $old . '/' . hash('sha256', 'psrpt-looks:a1a1a1a1a1a1a1a1'), '3');
file_put_contents($work . '/looks/counts/' . $old . '/' . hash('sha256', 'psrpt-looks:b2b2b2b2b2b2b2b2'), '4');
file_put_contents($work . '/looks/counts/' . $old . '/' . hash('sha256', 'psrpt-looks-owner:x'), '1');
[$before] = $lib('return psrpt_looks_downloads($in[0], 3);', [$work . '/looks/counts']);
[$s] = call($url, 'POST', ['v' => '1', 'action' => 'get', 'id' => 'neon-night', 'key' => $key('d4d4d4d4d4d4d4d4', time() + 3600)]);
$days = (string) @file_get_contents($work . '/looks/counts/days.txt');
check('a fetch clears the old day and keeps its sums', $s === 200 && !is_dir($work . '/looks/counts/' . $old) && $days === "$old 8 3 2\n", [$s, $days]);
[$after] = $lib('return psrpt_looks_downloads($in[0], 3);', [$work . '/looks/counts']);
check('the days read the same before and after, today\'s folder too, the newest first', ($before[$old] ?? null) === [8, 3, 2] && ($after[$old] ?? null) === [8, 3, 2]
    && array_keys($after)[0] === gmdate('Y-m-d') && ($after[gmdate('Y-m-d')][0] ?? 0) === ($before[gmdate('Y-m-d')][0] ?? 0) + 1, [$before, $after]);
file_put_contents($work . '/looks/counts/days.txt', gmdate('Y-m-d', time() - 800 * 86400) . " 1 1 0\n" . $days);
mkdir($work . '/looks/counts/' . gmdate('Y-m-d', time() - 3 * 86400), 0700, true);
call($url, 'POST', ['v' => '1', 'action' => 'get', 'id' => 'neon-night', 'key' => $key('d4d4d4d4d4d4d4d4', time() + 3600)]);
check('the sums of days more than two years ago go', (string) @file_get_contents($work . '/looks/counts/days.txt') === "$old 8 3 2\n" . gmdate('Y-m-d', time() - 3 * 86400) . " 0 0 0\n",
    (string) @file_get_contents($work . '/looks/counts/days.txt'));

// A new pool in place of the old one, as the website's admin panel puts it there: only when every key is
// the project's for its line, and nothing of the pool in place or of the ids given is lost
$pool_file = $work . '/looks/codes/pool.txt';
$all_ids = array_merge($pool_ids, $more, $last);
$signed_pool = function (array $ids, int $months, ?string $with = null) use ($key, $month0, $expiry): string {
    $out = "# ControlTogether supporter keys signed ahead for the shop (test)\n";
    foreach ($ids as $id) {
        for ($m = $month0 - 1; $m < $month0 + $months; $m++) {
            $out .= $id . ' ' . sprintf('%04d-%02d', intdiv($m, 12), $m % 12 + 1) . ' ' . $expiry($m) . ' ' . $key($id, $expiry($m), $with) . "\n";
        }
    }
    return $out;
};
$install = fn (string $text) => $lib('return psrpt_looks_pool_install($codes, $in[0]);', [$text])[0];
$extended = $signed_pool(array_merge($all_ids, ['f0f0f0f0f0f0f0f0']), 20);
$r = $install($extended);
check('an extended pool is put in place: its ids, the new ones, its keys and how far they reach', ($r['ok'] ?? false) === true && ($r['ids'] ?? 0) === count($all_ids) + 1
    && ($r['new'] ?? 0) === 1 && ($r['keys'] ?? 0) === (count($all_ids) + 1) * 21 && ($r['last'] ?? '') === sprintf('%04d-%02d', intdiv($month0 + 19, 12), ($month0 + 19) % 12 + 1)
    && (string) file_get_contents($pool_file) === $extended, $r);
check('readable by the server\'s user alone, nothing left beside it', substr(sprintf('%o', fileperms($pool_file)), -4) === '0600' && glob($pool_file . '.*') === [], glob($work . '/looks/codes/*'));
$bad_line = explode("\n", $extended);
$bad_line[5] = substr($bad_line[5], 0, -3);
$mismatch = $all_ids[0] . ' ' . sprintf('%04d-%02d', intdiv($month0 + 30, 12), ($month0 + 30) % 12 + 1) . ' ' . $expiry($month0 + 31) . ' ' . $key($all_ids[0], $expiry($month0 + 31)) . "\n";
foreach ([
    'signed with another key pair' => [$signed_pool(array_merge($all_ids, ['f0f0f0f0f0f0f0f0']), 25, sodium_crypto_sign_secretkey(sodium_crypto_sign_keypair())), 'signature'],
    'without an id of the pool in place' => [$signed_pool(array_merge(array_slice($all_ids, 1), ['f0f0f0f0f0f0f0f0']), 25), 'lost'],
    'a new file with other ids' => [$signed_pool([bin2hex(random_bytes(8))], 25), 'lost'],
    'reaching less far' => [$signed_pool(array_merge($all_ids, ['f0f0f0f0f0f0f0f0']), 10), 'lost'],
    'with a broken line' => [implode("\n", $bad_line), 'format'],
    'with a key for another month than its line' => [$extended . $mismatch, 'signature'],
    'without a key' => ["# nothing\n", 'format'],
] as $what => [$text, $why]) {
    $r = $install($text);
    check("no pool $what: refused as a whole, the old one stays", ($r['ok'] ?? true) === false && ($r['why'] ?? '') === $why
        && strpos((string) ($r['error'] ?? ''), 'psrpt-s1.') === false && (string) file_get_contents($pool_file) === $extended, [$what, $r]);
}
file_put_contents($work . '/looks/codes/pool-used.txt', "abababababababab\n", FILE_APPEND);
$r = $install($signed_pool(array_merge($all_ids, ['f0f0f0f0f0f0f0f0']), 22));
check('nor one without an id given to a membership', ($r['why'] ?? '') === 'lost' && strpos((string) ($r['error'] ?? ''), 'abababababababab') !== false, $r);
// The signature alone, whatever the expiry and the withdrawn ids say: a pool holds both
[$both] = $lib('return [psrpt_looks_signed($in[0]), psrpt_looks_supporter($in[0]), psrpt_looks_signed($in[1]), psrpt_looks_supporter($in[1])];',
    [$key('c3c3c3c3c3c3c3c3', time() + 3600), $key('d5d5d5d5d5d5d5d5', time() - 60)]);
check('a withdrawn or run-out key is still the project\'s, but valid nowhere', ($both[0]['id'] ?? '') === 'c3c3c3c3c3c3c3c3' && $both[1] === 'this key was withdrawn'
    && ($both[2]['id'] ?? '') === 'd5d5d5d5d5d5d5d5' && $both[3] === 'this key has run out', $both);

// Restoring a purchase. The e-mail address of the Ko-fi order proves it, never the code alone; it is
// kept only as a keyed hash (the mail mark, the shop's webhook's formula), and mail goes out only on request
$mark = fn (string $address): string => hash_hmac('sha256', 'psrpt-kofi-email:' . mb_strtolower(trim($address)), 'test-mark-key');
$mails = function () use ($work): array {
    $all = array_map(fn ($l) => json_decode($l, true), @file($work . '/mail.log', FILE_IGNORE_NEW_LINES | FILE_SKIP_EMPTY_LINES) ?: []);
    @unlink($work . '/mail.log');
    return $all;
};
$code_path = fn (string $code): string => $work . '/looks/codes/' . hash('sha256', $code) . '.json';
$record_of = fn (string $code): array => json_decode((string) @file_get_contents($code_path($code)), true) ?: [];
$edit_record = function (string $code, callable $change) use ($code_path): void {
    file_put_contents($code_path($code), json_encode($change(json_decode((string) file_get_contents($code_path($code)), true)), JSON_UNESCAPED_SLASHES));
};
$index_of = fn (string $owner): array => json_decode((string) @file_get_contents($work . '/looks/codes/owners/' . hash('sha256', $owner) . '.json'), true)['codes'] ?? [];
$post = fn (array $fields) => call($url, 'POST', ['v' => '1'] + $fields);
$codes_in = fn (string $text): array => preg_match_all('/[2-9A-HJ-NP-Z]{4}-[2-9A-HJ-NP-Z]{4}-[2-9A-HJ-NP-Z]{4}-[2-9A-HJ-NP-Z]{4}/', $text, $m) ? $m[0] : [];
$number_in = fn (array $mail): string => preg_match('/\b([0-9]{6})\b/', (string) ($mail['text'] ?? ''), $m) ? $m[1] : '';
// An e-mail's HTML in the project's layout: the app's icon and new name, the website in the footer, nothing
// from GitHub or the old name, and the text in it escaped (no tag but the layout's own)
$html_ok = fn (string $html): bool => strpos($html, '<!DOCTYPE html>') === 0 && strpos($html, 'Control<span style=\'color: #f0469b;\'>Together</span>') !== false
    && strpos($html, "src='https://controltogether.com/img/icon-192.png'") !== false && strpos($html, 'PSRemotePlay') === false
    && strpos($html, 'github.com') === false && preg_match('/&#(?:8199|65279|847|8204|173);/', $html) === 0 && preg_match_all('/<(?!\/?(?:html|head|meta|style|title|body|div|table|tr|td|span|img|h1|p|a|b|br)\b|!DOCTYPE)/', $html) === 0;
$buyers = array_map(fn () => $b64(random_bytes(32)), range(0, 9));
$h = fn (string $owner): string => hash('sha256', $owner);

[$same] = $lib('return [psrpt_looks_mail_mark("test-mark-key", "  Buyer@Example.COM "), psrpt_looks_mail_mark("another-key", "buyer@example.com")];');
check('the mail mark is the shop\'s keyed hash of the address, in lower case and trimmed', ($same[0] ?? '') === $mark('buyer@example.com')
    && ($same[1] ?? '') !== ($same[0] ?? ''), $same);
[$cm] = $lib('return psrpt_looks_code_create($codes, ["neon-night", "ember"], "kofi-order-0100", "", $in[0]);', [$mark('buyer@example.com')]);
[$cm2] = $lib('return psrpt_looks_code_create($codes, ["ember"], "kofi-order-0101", "", $in[0]);', [$mark('buyer@example.com')]);
[$plain] = $lib('return psrpt_looks_code_create($codes, ["ember"], "kofi-order-0102");');
$cm = (string) $cm;
$cm2 = (string) $cm2;
$plain = (string) $plain;
check('a code from the shop keeps the mark of its order\'s address, never the address', ($record_of($cm)['mail'] ?? '') === $mark('buyer@example.com')
    && strpos((string) file_get_contents($code_path($cm)), 'example') === false && !isset($record_of($plain)['mail']), [$record_of($cm), $record_of($plain)]);
foreach ([0, 1, 2] as $i) {
    $redeem($cm, $buyers[$i]);
    $redeem($plain, $buyers[$i + 4]);
}
check('redeeming notes when the code saw each installation', count($record_of($cm)['seen'] ?? []) === 3
    && abs(($record_of($cm)['seen'][$h($buyers[0])] ?? 0) - time()) < 60, $record_of($cm));

// Without the key and the mailer (as before this was added): no lost and no move, and a full code says it cannot move
touch($work . '/no-mailer');
[$s, , $b] = $redeem($cm, $buyers[3]);
check('without a mailer a full code says it cannot be moved', $s === 403 && ($b['code'] ?? '') === 'full' && ($b['move'] ?? null) === false, [$s, $b]);
foreach (['lost' => ['email' => 'buyer@example.com'], 'move' => ['code' => $cm, 'owner' => $buyers[3], 'email' => 'buyer@example.com'],
    'move_confirm' => ['code' => $cm, 'owner' => $buyers[3], 'number' => '123456']] as $what => $fields) {
    [$s, , $b] = $post(['action' => $what] + $fields);
    check("without a mailer, $what answers 501", $s === 501 && ($b['ok'] ?? null) === false && ($b['code'] ?? '') === 'unavailable', [$s, $b]);
}
[$s, , $b] = $post(['action' => 'release', 'owner' => $buyers[9]]);
check('release needs no mailer, and an installation without codes releases nothing', $s === 200 && ($b['released'] ?? -1) === 0, [$s, $b]);
check('and no e-mail went out', $mails() === []);
unlink($work . '/no-mailer');
[$s, , $b] = $redeem($cm, $buyers[3]);
[$s2, , $b2] = $redeem($plain, $buyers[7]);
check('a full code with the mark can be moved, one without cannot', $s === 403 && ($b['code'] ?? '') === 'full' && ($b['move'] ?? null) === true
    && $s2 === 403 && ($b2['move'] ?? null) === false, [$b, $b2]);

// A lost code: a new one in its place for each code of the address, in one e-mail; the old ones stop working
[$s, , $b] = $post(['action' => 'lost', 'email' => 'not an address']);
check('lost wants an e-mail address', $s === 400, [$s, $b]);
[$s, $raw_unknown] = $post(['action' => 'lost', 'email' => 'nobody@example.org']);
check('an address that bought nothing: the usual answer, and no e-mail', $s === 200 && $mails() === [], [$s, $raw_unknown]);
[$s, $raw_known] = $post(['action' => 'lost', 'email' => ' BUYER@example.com ']);
$sent = $mails();
check('an address that bought: the very same answer', $s === 200 && $raw_known === $raw_unknown && $raw_known === '{"v":1,"ok":true}', [$raw_known, $raw_unknown]);
$new = $codes_in((string) ($sent[0]['text'] ?? ''));
check('one e-mail to the address as typed, with a new code for each of its codes', count($sent) === 1 && ($sent[0]['to'] ?? '') === 'BUYER@example.com'
    && count($new) === 2 && !in_array($cm, $new, true) && !in_array($cm2, $new, true) && strpos((string) ($sent[0]['text'] ?? ''), 'Neon Night, Ember') !== false, $sent);
$cm_new = '';
foreach (explode("\n", (string) ($sent[0]['text'] ?? '')) as $line) {
    if (strpos($line, 'Neon Night') !== false) {
        $cm_new = $codes_in($line)[0] ?? '';
    }
}
$html = (string) ($sent[0]['html'] ?? '');
check('the e-mail goes as HTML too, in the layout of the shop\'s e-mails: the same codes, each in its box with what it is for',
    $html_ok($html) && $codes_in($html) === $new && strpos($html, 'for Neon Night, Ember') !== false
    && strpos($html, 'Your new codes') !== false, $html);
[$s, , $b] = $redeem($cm, $buyers[0]);
[$s2, , $b2] = $redeem($cm2, $buyers[5]);
check('the old codes no longer redeem, and say they were replaced', $s === 410 && ($b['code'] ?? '') === 'replaced' && $s2 === 410, [$s, $b, $s2]);
check('the replaced code keeps nothing but when', array_keys($record_of($cm)) === ['v', 'replaced'], $record_of($cm));
$rec = $record_of($cm_new);
check('the new code has the old one\'s looks, order, mark, installations and when it saw them', ($rec['looks'] ?? null) === ['neon-night', 'ember']
    && ($rec['order'] ?? '') === hash('sha256', 'kofi-order-0100') && ($rec['mail'] ?? '') === $mark('buyer@example.com')
    && ($rec['owners'] ?? null) === [$h($buyers[0]), $h($buyers[1]), $h($buyers[2])] && count($rec['seen'] ?? []) === 3, $rec);
check('the installations\' lists point at the new code', $index_of($buyers[0]) === [hash('sha256', $cm_new)], $index_of($buyers[0]));
[$s, $raw] = $own('neon-night', $buyers[0]);
[$s2, , $b2] = $redeem($cm_new, $buyers[1]);
[$s3, , $b3] = $redeem($cm_new, $buyers[3]);
check('its computers keep working with it, and a fourth is still refused', $s === 200 && strpos($raw, '{"licensee":"' . $order_stamp('kofi-order-0100') . '",') === 0
    && $s2 === 200 && $s3 === 403, [$s, $s2, $b2, $s3]);
// A mailer that fails: nothing changes
$files_before = array_map('file_get_contents', glob($work . '/looks/codes/*.json') ?: []);
touch($work . '/mail-fails');
$post(['action' => 'lost', 'email' => 'buyer@example.com']);
unlink($work . '/mail-fails');
$files_after = array_map('file_get_contents', glob($work . '/looks/codes/*.json') ?: []);
[$s] = $redeem($cm_new, $buyers[0]);
check('when the e-mail cannot be sent, the codes stay as they were', $s === 200 && $mails() === [] && $files_after === $files_before, count($files_after));
// Three a day per address: the third goes out, the fourth gets the same answer and no e-mail
$post(['action' => 'lost', 'email' => 'buyer@example.com']);
$sent = $mails();
[$s, $raw] = $post(['action' => 'lost', 'email' => 'buyer@example.com']);
check('three new codes a day per address, then the same answer without an e-mail', count($sent) === 1 && $s === 200 && $raw === $raw_unknown && $mails() === [], [$sent, $raw]);
foreach (explode("\n", (string) ($sent[0]['text'] ?? '')) as $line) {
    if (strpos($line, 'Neon Night') !== false) {
        $cm = $codes_in($line)[0] ?? '';
    }
}
check('the codes went round again', $cm !== '' && $cm !== $cm_new && ($record_of($cm)['owners'] ?? null) === [$h($buyers[0]), $h($buyers[1]), $h($buyers[2])], $record_of($cm));

// Moving a full code to a new computer: a number to the order's address, typed in the new computer
$move = fn (string $owner, string $email) => $post(['action' => 'move', 'code' => $cm, 'owner' => $owner, 'email' => $email]);
$confirm = fn (string $owner, string $number) => $post(['action' => 'move_confirm', 'code' => $cm, 'owner' => $owner, 'number' => $number]);
[$s, $raw] = $move($buyers[3], 'someone@else.example');
check('another address: the usual answer, and no number', $s === 200 && $raw === $raw_unknown && $mails() === [], [$s, $raw]);
[$s, $raw] = $move($buyers[3], 'Buyer@Example.com');
$sent = $mails();
$number = $number_in($sent[0] ?? []);
check('the order\'s address: the same answer, and a number of six digits to it', $s === 200 && $raw === $raw_unknown && count($sent) === 1
    && ($sent[0]['to'] ?? '') === 'Buyer@Example.com' && $number !== '', $sent);
check('the number goes as HTML too, large in its box, with the code\'s last four', $html_ok((string) ($sent[0]['html'] ?? ''))
    && strpos((string) $sent[0]['html'], '>' . $number . '</div>') !== false && strpos((string) $sent[0]['html'], 'ending in ' . substr($cm, -4)) !== false, $sent);
check('the code keeps a hash of the number, never the number', !preg_match('/(?<![0-9])' . $number . '(?![0-9])/', (string) file_get_contents($code_path($cm)))
    && ($record_of($cm)['move']['owner'] ?? '') === $h($buyers[3]), $record_of($cm));
$wrong = sprintf('%06d', ((int) $number + 1) % 1000000);
[$s, , $b] = $confirm($buyers[3], $wrong);
check('a wrong number, with the tries left', $s === 403 && ($b['code'] ?? '') === 'wrong' && ($b['left'] ?? 0) === 4, [$s, $b]);
[$s] = $confirm($buyers[3], '12a456');
check('six digits or nothing', $s === 400, $s);
[$s, , $b] = $confirm($buyers[4], $number);
check('the number works only on the computer it was asked for on', $s === 404 && ($b['code'] ?? '') === 'none', [$s, $b]);
$edit_record($cm, function (array $r): array {
    $r['move']['until'] = time() - 1;
    return $r;
});
[$s, , $b] = $confirm($buyers[3], $number);
[$s2, , $b2] = $confirm($buyers[3], $number);
check('after an hour the number has run out, and then is gone', $s === 410 && ($b['code'] ?? '') === 'expired' && $s2 === 404, [$s, $b, $s2]);
// Five wrong numbers make it void
$move($buyers[3], 'buyer@example.com');
$number = $number_in($mails()[0] ?? []);
$wrong = sprintf('%06d', ((int) $number + 1) % 1000000);
$said = [];
foreach (range(1, 5) as $try) {
    [$s, , $b] = $confirm($buyers[3], $wrong);
    $said[] = [$s, $b['code'] ?? '', $b['left'] ?? null];
}
[$s, , $b] = $confirm($buyers[3], $number);
check('the fifth wrong number makes it void, the right one comes too late', $said === [[403, 'wrong', 4], [403, 'wrong', 3], [403, 'wrong', 2], [403, 'wrong', 1], [403, 'tries', null]]
    && $s === 404, [$said, $s, $b]);
// The right number: this computer takes the place of the one seen longest ago (never seen counts as oldest)
$edit_record($cm, function (array $r) use ($h, $buyers): array {
    $r['seen'] = [$h($buyers[0]) => time(), $h($buyers[1]) => time() - 3 * 86400];
    return $r;
});
$move($buyers[3], 'buyer@example.com');
[$s, , $b] = $confirm($buyers[3], $number_in($mails()[0] ?? []));
check('the right number moves the code here and answers as redeeming does', $s === 200 && ($b['looks'] ?? null) === ['neon-night', 'ember'], [$s, $b]);
check('in the place of the one never seen', ($record_of($cm)['owners'] ?? null) === [$h($buyers[0]), $h($buyers[1]), $h($buyers[3])]
    && !isset($record_of($cm)['seen'][$h($buyers[2])]) && !isset($record_of($cm)['move']), $record_of($cm));
[$s, , $b] = $own('neon-night', $buyers[2]);
[$s2] = $own('neon-night', $buyers[3]);
[$s3, , $b3] = $redeem($cm, $buyers[2]);
check('the computer that made room gets no more updates, and cannot take its place back by itself', $s === 403 && $s2 === 200 && $s3 === 403
    && !in_array(hash('sha256', $cm), $index_of($buyers[2]), true) && in_array(hash('sha256', $cm), $index_of($buyers[3]), true), [$s, $s2, $s3, $b3]);
$move($buyers[4], 'buyer@example.com');
$confirm($buyers[4], $number_in($mails()[0] ?? []));
check('the next move takes the place of the one seen longest ago', ($record_of($cm)['owners'] ?? null) === [$h($buyers[0]), $h($buyers[3]), $h($buyers[4])], $record_of($cm));
// A code notes an installation at most once a day, also when it fetches a pack
$edit_record($cm, function (array $r) use ($h, $buyers): array {
    $r['seen'][$h($buyers[0])] = time() - 2 * 86400;
    return $r;
});
$own('neon-night', $buyers[0]);
$fresh = $record_of($cm)['seen'][$h($buyers[0])] ?? 0;
$edit_record($cm, function (array $r) use ($h, $buyers): array {
    $r['seen'][$h($buyers[0])] = time() - 3600;
    return $r;
});
$own('ember', $buyers[0]);
check('fetching a pack notes the installation once a day, no more', abs($fresh - time()) < 60 && ($record_of($cm)['seen'][$h($buyers[0])] ?? 0) <= time() - 3590, [$fresh, $record_of($cm)]);
// Five numbers a code and day here (PSRPT_LOOKS_MOVES_PER_DAY): the sixth gets the same answer, and no e-mail
$move($buyers[5], 'buyer@example.com');
$sent = $mails();
[$s, $raw] = $move($buyers[6], 'buyer@example.com');
check('a limit of numbers per code and day', count($sent) === 1 && $s === 200 && $raw === $raw_unknown && $mails() === [], [$sent, $raw]);

// Release: a computer being sold or reset gives up its places on all its codes
[$s, , $b] = $post(['action' => 'release', 'owner' => $buyers[4]]);
check('release gives up every place of the installation', $s === 200 && ($b['released'] ?? 0) === 2
    && !in_array($h($buyers[4]), $record_of($cm)['owners'] ?? [], true) && !in_array($h($buyers[4]), $record_of($plain)['owners'] ?? [], true)
    && !isset($record_of($cm)['seen'][$h($buyers[4])]) && !is_file($work . '/looks/codes/owners/' . $h($buyers[4]) . '.json'), [$s, $b, $record_of($cm)]);
[$s] = $own('ember', $buyers[4]);
[$s2] = $redeem($plain, $buyers[7]);
check('it gets no more updates, and another computer can take the place', $s === 403 && $s2 === 200, [$s, $s2]);
[$s, , $b] = $post(['action' => 'release', 'owner' => 'abc']);
check('no release without a token', $s === 400, [$s, $b]);

// The operator puts the mark on an order from before (by its order or by a code), then the buyer can restore it
[$st, $out, $err] = $cli(['mail', 'kofi-order-0102', 'Late@Buyer.example']);
check('"mail" puts the mark on the codes of an order', $st === 0 && strpos($out, '1 code(s)') !== false && ($record_of($plain)['mail'] ?? '') === $mark('late@buyer.example'), [$st, $out, $err]);
[$st, $out] = $cli(['issue', 'kofi-order-0103', 'neon-night']);
$issued = $codes_in($out)[0] ?? '';
[$st2, $out2, $err2] = $cli(['mail', strtolower($issued), 'late@buyer.example']);
[$st3] = $cli(['mail', 'kofi-order-9999', 'late@buyer.example']);
[$st4] = $cli(['mail', 'kofi-order-0103', 'not an address']);
check('or on one code; nothing for an unknown order or a wrong address', $st2 === 0 && ($record_of($issued)['mail'] ?? '') === $mark('late@buyer.example')
    && $st3 === 1 && $st4 === 1, [$st2, $out2, $err2, $st3, $st4]);
[, $out] = $cli(['find', 'kofi-order-0103']);
check('"find" says whether a code has the mark', strpos($out, 'with the mark of its e-mail address') !== false, $out);
touch($work . '/no-mailer');
[$st, , $err] = $cli(['mail', 'kofi-order-0102', 'late@buyer.example']);
unlink($work . '/no-mailer');
check('"mail" needs the key', $st === 1 && strpos($err, 'PSRPT_LOOKS_MAIL_KEY') !== false, [$st, $err]);
$post(['action' => 'lost', 'email' => 'late@buyer.example']);
$sent = $mails();
[$s] = $own('ember', $buyers[5]);
check('then lost works for it: both codes, and the computers keep their looks', count($sent) === 1 && count($codes_in((string) ($sent[0]['text'] ?? ''))) === 2
    && $s === 200 && ($redeem($plain, $buyers[5])[0] ?? 0) === 410, $sent);

// A membership's code moves too: the computer that made room leaves the membership's place
file_put_contents($work . '/looks/codes/pool.txt', $pool_text([bin2hex(random_bytes(8))], 3));
$pay(7, 'Supporter', 1, 31);
[$cmm] = $lib('return psrpt_looks_code_create($codes, [], "kofi-member-7", $in[0], $in[1]);', [$members[7], $mark('member@example.com')]);
$cmm = (string) $cmm;
foreach ([6, 7, 8] as $i) {
    $redeem($cmm, $buyers[$i]);
}
[$s, , $b] = $redeem($cmm, $buyers[9]);
$edit_record($cmm, function (array $r) use ($h, $buyers): array {
    $r['seen'] = [$h($buyers[6]) => time(), $h($buyers[8]) => time()];
    return $r;
});
$post(['action' => 'move', 'code' => $cmm, 'owner' => $buyers[9], 'email' => 'member@example.com']);
[$s2, , $b2] = $post(['action' => 'move_confirm', 'code' => $cmm, 'owner' => $buyers[9], 'number' => $number_in($mails()[0] ?? [])]);
[$place] = $lib('return psrpt_looks_member_read($codes, $in[0])["places"][0] ?? null;', [$members[7]]);
[$s3] = $renew($buyers[7]);
check('a membership\'s code moves: its key here, the place passed on', $s === 403 && ($b['move'] ?? null) === true && $s2 === 200 && ($b2['member'] ?? '') === 'active'
    && ($b2['key'] ?? '') !== '' && ($place['owners'] ?? null) === [$h($buyers[6]), $h($buyers[8]), $h($buyers[9])] && $s3 === 404, [$b, $b2, $place, $s3]);

check('the codes folder keeps no e-mail address', array_filter(array_merge(glob($work . '/looks/codes/*.json') ?: [], glob($work . '/looks/codes/*/*') ?: []),
    fn ($f) => is_file($f) && preg_match('/example|buyer\.example/i', (string) file_get_contents($f))) === []);

// Controller skins (docs/controller-skins.md): released ones listed and handed out to anybody; a look's
// skin only with its look, on the look's day in looks.json and with its pack there, never on a day of its
// own; codes that cover skins, and credits a buyer spends on skins of their choice
$look_day = gmdate('Y-m-d', time() + 6 * 86400);
$looks_now = json_decode((string) file_get_contents($work . '/looks/looks.json'), true);
$looks_now['looks'][] = ['id' => 'monday-look', 'name' => 'Monday Look', 'from' => $look_day];
file_put_contents($work . '/looks/looks.json', json_encode($looks_now));
file_put_contents($work . '/looks/monday-look.psrptpack', '{"psrptpack":1}');
$skin_file = fn (string $id) => "PSKN\x01" . str_repeat("\x07", 64) . "\x00\x00\x01\x00" . 'skin of ' . $id;
foreach (['night-drive', 'monday-skin', 'walnut', 'pixel-quest', 'early-bird', 'later-skin', 'no-look-skin'] as $sid) {
    file_put_contents($work . '/looks/' . $sid . '.psrptskin', $skin_file($sid));
}
file_put_contents($work . '/looks/skins.json', json_encode(['skins' => [
    ['id' => 'night-drive', 'name' => 'Neon Night', 'family' => 'look', 'look' => 'neon-night', 'kofi' => 'AB12',
        'about' => "Gloss black,\n\ta neon rim\u{0000} and a sunset.  "],
    // Its look comes out next Monday: the skin with it, whatever day it says itself
    ['id' => 'monday-skin', 'name' => 'Monday Skin', 'family' => 'look', 'look' => 'monday-look', 'from' => '2020-01-01', 'about' => 'A secret line of Monday.'],
    ['id' => 'walnut', 'name' => 'Walnut', 'family' => 'classic', 'about' => str_repeat('w', 300)],
    ['id' => 'pixel-quest', 'name' => 'Pixel Quest', 'family' => 'own', 'from' => '2020-02-02'],
    ['id' => 'later-skin', 'name' => 'Later Skin', 'family' => 'own', 'from' => gmdate('Y-m-d', time() + 9 * 86400)],
    // A look looks.json lists but whose pack is not there, and one it does not list at all
    ['id' => 'early-bird', 'name' => 'Early Bird', 'family' => 'look', 'look' => 'missing'],
    ['id' => 'no-look-skin', 'name' => 'No Look', 'family' => 'look', 'look' => 'not-in-looks-json'],
    ['id' => 'no-file', 'name' => 'No File', 'family' => 'own'],
    ['id' => '../escape', 'name' => 'Escape'],
]]));
[$s, , $b] = call($url, 'GET', ['v' => '1']);
$skin_ids = array_column($b['skins'] ?? [], 'id');
check('the released skins are listed, with the looks', $s === 200 && $skin_ids === ['night-drive', 'walnut', 'pixel-quest'] && count($b['looks'] ?? []) > 0, $skin_ids);
$first = ($b['skins'] ?? [[]])[0];
check('with name, family, look, size and Ko-fi item', ($first['name'] ?? '') === 'Neon Night' && ($first['family'] ?? '') === 'look' && ($first['look'] ?? '') === 'neon-night'
    && ($first['size'] ?? 0) === strlen($skin_file('night-drive')) && ($first['kofi'] ?? '') === 'ab12', $first);
check('a look\'s skin is nowhere before its look\'s day: not by id, name or anything', strpos(json_encode($b), 'monday') === false && strpos(json_encode($b), 'Monday Skin') === false, $b);
$abouts = array_column($b['skins'] ?? [], 'about', 'id');
check('one line about a skin, as one line of text', ($abouts['night-drive'] ?? '') === 'Gloss black, a neon rim and a sunset.', $abouts);
check('at most 240 characters of it, and none for a skin without one', strlen($abouts['walnut'] ?? '') === 240 && !isset($abouts['pixel-quest']), $abouts);
check('and not the line of a skin before its day', strpos(json_encode($b), 'secret line') === false, $b);
check('nor a look\'s skin without its look\'s pack, or of a look looks.json does not have', !array_intersect($skin_ids, ['early-bird', 'no-look-skin', 'later-skin', 'no-file']), $skin_ids);
[$s, $raw, , $type] = call($url, 'GET', ['v' => '1', 'skin' => 'walnut']);
check('a released skin\'s file, for anybody', $s === 200 && $raw === $skin_file('walnut') && $type === 'application/octet-stream', [$s, $type]);
foreach (['monday-skin', 'later-skin', 'early-bird', 'no-file', '../escape', 'secret.txt'] as $sid) {
    [$s, $raw] = call($url, 'GET', ['v' => '1', 'skin' => $sid]);
    check("no file of $sid", $s === 404 && strpos($raw, 'skin of') === false, [$s, substr($raw, 0, 40)]);
}

// The next look's skin is teased with it ("next"."skin"): its tease alone, never its id, name or Ko-fi item;
// none without its tease or its file, none for a skin of a later look
$plain_skins = (string) file_get_contents($work . '/looks/skins.json');
$looks_now['looks'][count($looks_now['looks']) - 1]['hint'] = 'Rain on the first day of the week.';
$looks_now['looks'][] = ['id' => 'later-look', 'name' => 'Later Look', 'from' => gmdate('Y-m-d', time() + 20 * 86400), 'hint' => 'Further off.'];
file_put_contents($work . '/looks/looks.json', json_encode($looks_now));
file_put_contents($work . '/looks/later-look.psrptpack', '{"psrptpack":1}');
$teased_skins = json_decode($plain_skins, true);
$teased_skins['skins'][] = ['id' => 'later-look-skin', 'name' => 'Later Look Skin', 'family' => 'look', 'look' => 'later-look', 'kofi' => 'CD34'];
file_put_contents($work . '/looks/skins.json', json_encode($teased_skins));
file_put_contents($work . '/looks/later-look-skin.psrptskin', $skin_file('later-look-skin'));
file_put_contents($work . '/looks/later-look-skin-tease.png', $png(5, 4));
file_put_contents($work . '/looks/monday-skin-tease.png', $png(9, 7, 'Monday Skin, monday-skin'));
file_put_contents($work . '/looks/later-skin-tease.png', $png(9, 7));
[$b, $raw, $headers] = $list();
$next = $b['next'] ?? null;
check('the next look\'s skin is teased with it: "skin" with its tease and nothing else', is_array($next) && ($next['from'] ?? '') === $look_day
    && array_keys($next) === ['from', 'hint', 'skin'] && is_array($next['skin'] ?? null) && array_keys($next['skin']) === ['tease'], $next);
$skin_tease = base64_decode((string) (($next['skin'] ?? [])['tease'] ?? ''), true);
check('its tease is the skin\'s picture, without the text written into the file', $skin_tease === $png(9, 7), strlen((string) $skin_tease));
$leaks = [];
foreach (['the id' => 'monday-skin', 'the name' => 'monday skin', 'the Ko-fi item of a later one' => 'cd34', 'a later one' => 'later-look-skin'] as $what => $needle) {
    foreach (['the answer' => $raw, 'the headers' => $headers, 'the tease' => (string) $skin_tease] as $where => $text) {
        if (stripos($text, $needle) !== false || stripos(str_replace(['-', ' '], '', $text), str_replace(['-', ' '], '', $needle)) !== false) {
            $leaks[] = "$what in $where";
        }
    }
}
check('nothing of the skin leaks: no id or name, in the answer, its headers or the tease', $leaks === [], $leaks);
check('and the skin is still not listed', !in_array('monday-skin', array_column($b['skins'] ?? [], 'id'), true));
rename($work . '/looks/monday-skin.psrptskin', $work . '/looks/monday-skin.away');
$next = $list()[0]['next'] ?? null;
check('no skin teased while its file is not there', is_array($next) && ($next['from'] ?? '') === $look_day && !array_key_exists('skin', $next), $next);
rename($work . '/looks/monday-skin.away', $work . '/looks/monday-skin.psrptskin');
foreach (['missing' => null, 'larger than 2 KB' => $png(9, 7, str_repeat('x', 2100)), '13 wide' => $png(13, 7), 'a JPEG' => "\xFF\xD8\xFF\xE0" . str_repeat('z', 200)] as $what => $bytes) {
    @unlink($work . '/looks/monday-skin-tease.png');
    if ($bytes !== null) {
        file_put_contents($work . '/looks/monday-skin-tease.png', $bytes);
    }
    $next = $list()[0]['next'] ?? null;
    check("no skin teased when its tease is $what, not the later look's skin either, the rest of \"next\" still there", is_array($next)
        && ($next['from'] ?? '') === $look_day && !array_key_exists('skin', $next), $next);
}
file_put_contents($work . '/looks/skins.json', $plain_skins);
array_pop($looks_now['looks']);
unset($looks_now['looks'][count($looks_now['looks']) - 1]['hint']);
file_put_contents($work . '/looks/looks.json', json_encode($looks_now));
foreach (['later-look.psrptpack', 'later-look-skin.psrptskin', 'later-look-skin-tease.png', 'monday-skin-tease.png', 'later-skin-tease.png'] as $gone) {
    @unlink($work . '/looks/' . $gone);
}

// Codes: a skin on its own, a look with its skin, skins to choose (credits)
[$st, $out, $err] = $cli(['issue', 'kofi-order-0201', 'skin:walnut']);
check('a code for one skin', $st === 0 && preg_match($code_re, $out, $m) === 1, [$st, $out, $err]);
$code_skin = $m[0] ?? '';
[$st, $out] = $cli(['issue', 'kofi-order-0202', 'neon-night', 'skin:night-drive']);
check('a code for a look with its skin', $st === 0 && preg_match($code_re, $out, $m) === 1, [$st, $out]);
$code_both = $m[0] ?? '';
[$st, $out] = $cli(['issue', 'kofi-order-0203', 'credits:4']);
check('a code with four skins to choose', $st === 0 && preg_match($code_re, $out, $m) === 1 && strpos($out, '4 skin(s) to choose') !== false, [$st, $out]);
$code_credits = $m[0] ?? '';
[$st, $out] = $cli(['issue', 'kofi-order-0204', 'monday-look', 'skin:monday-skin']);
check('a code for next Monday\'s look with its skin', $st === 0 && preg_match($code_re, $out, $m) === 1, [$st, $out]);
$code_monday = $m[0] ?? '';
[$st, , $err] = $cli(['issue', 'kofi-order-0205', 'skin:no-such-skin']);
check('no code for a skin skins.json does not have', $st === 1, [$st, $err]);
$skin_owner = $b64(random_bytes(32));
$redeem = fn (string $c, string $o) => call($url, 'POST', ['v' => '1', 'action' => 'redeem', 'code' => $c, 'owner' => $o]);
// A gift: the giver's app peeks into a code before it goes to a friend, and nothing is redeemed by that
$peek = fn (string $c) => call($url, 'POST', ['v' => '1', 'action' => 'peek', 'code' => $c]);
[$s, , $b] = $peek(strtolower(str_replace('-', ' ', $code_both)));
check('a peek says what a code holds, typed in any case', $s === 200 && ($b['looks'] ?? null) === ['neon-night'] && ($b['skins'] ?? null) === ['night-drive']
    && ($b['skin_credits'] ?? null) === 0 && ($b['used'] ?? null) === 0 && ($b['most'] ?? null) === 3 && !isset($b['member']), [$s, $b]);
[$s, , $b] = $peek($code_credits);
check('and the skins still to choose', $s === 200 && ($b['skins'] ?? null) === [] && ($b['skin_credits'] ?? null) === 4, [$s, $b]);
[$s, , $b] = $peek($code_monday);
check('a peek names no skin before its look\'s day either', $s === 200 && strpos(json_encode($b), 'monday-skin') === false, [$s, $b]);
foreach (['an unknown code' => ['ZZZZ-ZZZZ-ZZZZ-ZZZZ', 404], 'no code' => ['', 400], 'a malformed one' => ['ABCD-EFGH-IJKL-MNOP', 400]] as $what => [$bad, $status]) {
    [$s, , $b] = $peek($bad);
    check("no peek into $what", $s === $status && ($b['ok'] ?? null) === false && !isset($b['looks']), [$s, $b]);
}
[$s, , $b] = $redeem($code_skin, $skin_owner);
check('a skin\'s code redeems: no looks, the skin', $s === 200 && ($b['looks'] ?? null) === [] && ($b['skins'] ?? null) === ['walnut'] && ($b['skin_credits'] ?? null) === 0, [$s, $b]);
[$s, , $b] = $redeem($code_both, $skin_owner);
check('the look\'s add-on: the look and its skin', $s === 200 && ($b['looks'] ?? null) === ['neon-night'] && ($b['skins'] ?? null) === ['night-drive'], [$s, $b]);
[$s, , $b] = $peek($code_both);
check('a peek after redeeming counts the installation, and wrote nothing itself', $s === 200 && ($b['used'] ?? null) === 1, [$s, $b]);
[$s, , $b] = $redeem($code_monday, $skin_owner);
check('next Monday\'s skin is not named before its day, by a code that covers it either', $s === 200 && ($b['skins'] ?? null) === [] && strpos(json_encode($b), 'monday-skin') === false, [$s, $b]);
[$s, , $b] = $redeem($code_credits, $skin_owner);
check('four skins to choose', $s === 200 && ($b['skins'] ?? null) === [] && ($b['skin_credits'] ?? null) === 4, [$s, $b]);
$choose = fn (string $c, string $o, string $sid) => call($url, 'POST', ['v' => '1', 'action' => 'choose', 'code' => $c, 'owner' => $o, 'skin' => $sid]);
[$s, , $b] = $choose($code_credits, $skin_owner, 'pixel-quest');
check('one chosen: for good, one credit less', $s === 200 && ($b['skins'] ?? null) === ['pixel-quest'] && ($b['skin_credits'] ?? null) === 3, [$s, $b]);
[$s, , $b] = $choose($code_credits, $skin_owner, 'pixel-quest');
check('not the same one twice', $s === 409 && ($b['code'] ?? '') === 'covered', [$s, $b]);
[$s, , $b] = $choose($code_credits, $skin_owner, 'monday-skin');
check('not next Monday\'s skin before its day', $s === 404, [$s, $b]);
foreach (['later-skin', 'early-bird', 'no-such-skin', '../escape'] as $sid) {
    [$s] = $choose($code_credits, $skin_owner, $sid);
    check("not $sid", $s === 404, $s);
}
[$s, , $b] = $choose($code_credits, $b64(random_bytes(32)), 'walnut');
check('only an installation that redeemed the code chooses', $s === 403 && ($b['code'] ?? '') === 'not_redeemed', [$s, $b]);
[$s, , $b] = $choose($code_skin, $skin_owner, 'night-drive');
check('a code without credits chooses nothing', $s === 403 && ($b['code'] ?? '') === 'none', [$s, $b]);
$other_owner = $b64(random_bytes(32));
$redeem($code_credits, $other_owner);
[$s, , $b] = $choose($code_credits, $other_owner, 'walnut');
check('another installation of the code chooses on, and gets what was chosen', $s === 200 && ($b['skins'] ?? null) === ['pixel-quest', 'walnut'] && ($b['skin_credits'] ?? null) === 2, [$s, $b]);
[$s, , $b] = $redeem($code_credits, $skin_owner);
check('the first sees the same', ($b['skins'] ?? null) === ['pixel-quest', 'walnut'] && ($b['skin_credits'] ?? null) === 2, $b);
$choose($code_credits, $skin_owner, 'night-drive');
[$s, , $b] = $redeem($code_credits, $skin_owner);
check('until none are left', ($b['skin_credits'] ?? null) === 1 && count($b['skins'] ?? []) === 3, $b);
// The day's limit of choices per code (6 here; the refusals above counted too)
$tries = 0;
do {
    [$s] = $choose($code_credits, $skin_owner, 'pixel-quest');
    $tries++;
} while ($s !== 429 && $tries < 10);
check('choosing is limited per code and day', $s === 429 && $tries < 10, [$s, $tries]);
// A lost code's new code keeps its skins and credits
[$lost_out] = $lib('return psrpt_looks_code_words(["skins" => ["walnut"], "skin_credits" => 2], []);', []);
check('a lost code\'s e-mail names its skins and credits', strpos((string) $lost_out, 'walnut') !== false && strpos((string) $lost_out, '2 controller skins to choose') !== false, $lost_out);

// On the look's day: listed, handed out, named to its code and choosable
$looks_now['looks'][count($looks_now['looks']) - 1]['from'] = gmdate('Y-m-d');
file_put_contents($work . '/looks/looks.json', json_encode($looks_now));
[$s, , $b] = call($url, 'GET', ['v' => '1']);
check('on its look\'s day the skin is listed', in_array('monday-skin', array_column($b['skins'] ?? [], 'id'), true), array_column($b['skins'] ?? [], 'id'));
[$s, $raw] = call($url, 'GET', ['v' => '1', 'skin' => 'monday-skin']);
check('and handed out', $s === 200 && $raw === $skin_file('monday-skin'), $s);
[$s, , $b] = $redeem($code_monday, $skin_owner);
check('and named to the code that covers it', ($b['skins'] ?? null) === ['monday-skin'], $b);
unlink($work . '/looks/monday-look.psrptpack');
[$s, , $b] = call($url, 'GET', ['v' => '1']);
check('a look whose pack is gone takes its skin with it', !in_array('monday-skin', array_column($b['skins'] ?? [], 'id'), true));

// Matching skins (docs/controller-skins.md, "Matching skins"): sets in skins.json, a set's skins listed
// only together and once all are out, a code for each friend the set is for, every one holding the whole
// set, and named so that a gift of one says what it is; credits choose no matching skin
$set_skins = json_decode((string) file_get_contents($work . '/looks/skins.json'), true);
$set_skins['skins'] = array_merge($set_skins['skins'], [
    ['id' => 'golden-hour', 'name' => 'Golden Hour', 'family' => 'matching', 'set' => 'perfect-fit'],
    ['id' => 'blue-hour', 'name' => 'Blue Hour', 'family' => 'matching', 'set' => 'perfect-fit'],
    ['id' => 'ace-of-hearts', 'name' => 'Ace of Hearts', 'family' => 'matching', 'set' => 'four-of-a-kind'],
    ['id' => 'ace-of-spades', 'name' => 'Ace of Spades', 'family' => 'matching', 'set' => 'four-of-a-kind'],
    ['id' => 'ace-of-clubs', 'name' => 'Ace of Clubs', 'family' => 'matching', 'set' => 'four-of-a-kind'],
    // its fourth comes later: none of the four is out before it
    ['id' => 'ace-of-diamonds', 'name' => 'Ace of Diamonds', 'family' => 'matching', 'set' => 'four-of-a-kind', 'from' => gmdate('Y-m-d', time() + 9 * 86400)],
    // a set skins.json does not have is no set; a look's skin is never of a set
    ['id' => 'lone-star', 'name' => 'Lone Star', 'family' => 'own', 'set' => 'no-such-set'],
    ['id' => 'set-of-a-look', 'name' => 'Set Of A Look', 'family' => 'look', 'look' => 'neon-night', 'set' => 'perfect-fit'],
    // a set of two with three skins named for it is no set at all
    ['id' => 'trio-1', 'name' => 'Trio 1', 'family' => 'matching', 'set' => 'odd-trio'],
    ['id' => 'trio-2', 'name' => 'Trio 2', 'family' => 'matching', 'set' => 'odd-trio'],
    ['id' => 'trio-3', 'name' => 'Trio 3', 'family' => 'matching', 'set' => 'odd-trio'],
]);
$set_skins['sets'] = [
    ['id' => 'perfect-fit', 'name' => 'Perfect Fit', 'of' => 2, 'kofi' => 'EF56', 'about' => "Two skies\ncut as one jigsaw."],
    ['id' => 'four-of-a-kind', 'name' => 'Four of a Kind', 'of' => 4, 'kofi' => 'GH78'],
    ['id' => 'odd-trio', 'name' => 'Odd Trio', 'of' => 2],
    ['id' => 'three-of-them', 'name' => 'Three', 'of' => 3],
    ['id' => '../escape', 'name' => 'Escape', 'of' => 2],
];
file_put_contents($work . '/looks/skins.json', json_encode($set_skins));
foreach (['golden-hour', 'blue-hour', 'ace-of-hearts', 'ace-of-spades', 'ace-of-clubs', 'ace-of-diamonds', 'lone-star', 'set-of-a-look', 'trio-1', 'trio-2', 'trio-3'] as $sid) {
    file_put_contents($work . '/looks/' . $sid . '.psrptskin', $skin_file($sid));
}
[$s, , $b] = call($url, 'GET', ['v' => '1']);
$listed = array_column($b['skins'] ?? [], null, 'id');
check('a set of matching skins is listed once all its skins are out', $s === 200 && array_column($b['sets'] ?? [], 'id') === ['perfect-fit']
    && (($b['sets'] ?? [[]])[0] ?? null) === ['id' => 'perfect-fit', 'name' => 'Perfect Fit', 'of' => 2, 'kofi' => 'ef56', 'about' => 'Two skies cut as one jigsaw.'], $b['sets'] ?? null);
check('its skins name their set', ($listed['golden-hour']['set'] ?? '') === 'perfect-fit' && ($listed['blue-hour']['set'] ?? '') === 'perfect-fit', $listed['golden-hour'] ?? null);
check('a set\'s skins come out together: none of the four while one is still to come', !array_intersect(array_keys($listed), ['ace-of-hearts', 'ace-of-spades', 'ace-of-clubs', 'ace-of-diamonds'])
    && strpos(json_encode($b), 'four-of-a-kind') === false, array_keys($listed));
check('a set skins.json does not have, or of a look\'s skin, is no set', isset($listed['lone-star']) && !isset($listed['lone-star']['set'])
    && isset($listed['set-of-a-look']) && !isset($listed['set-of-a-look']['set']), [$listed['lone-star'] ?? null, $listed['set-of-a-look'] ?? null]);
check('a set with more skins than it is for is no set, nor are its skins out', !array_intersect(array_keys($listed), ['trio-1', 'trio-2', 'trio-3']), array_keys($listed));
[$s] = call($url, 'GET', ['v' => '1', 'skin' => 'ace-of-hearts']);
check('nor the file of a set\'s skin before its whole set is out', $s === 404, $s);

[$st, $out, $err] = $cli(['issue', 'kofi-order-0401', 'set:perfect-fit']);
$pair = preg_match_all($code_re, $out, $m) === 2 ? $m[0] : [];
check('the operator makes a set\'s codes: one for each friend', $st === 0 && count($pair) === 2 && $pair[0] !== $pair[1], [$st, $out, $err]);
[$st, $out] = $cli(['issue', 'kofi-order-0402', 'set:four-of-a-kind']);
check('four for a set of four', $st === 0 && preg_match_all($code_re, $out) === 4, [$st, $out]);
[$st, , $err] = $cli(['issue', 'kofi-order-0403', 'set:odd-trio']);
[$st2] = $cli(['issue', 'kofi-order-0404', 'set:no-such-set']);
[$st3] = $cli(['issue', 'kofi-order-0405', 'neon-night', 'set:perfect-fit']);
check('none for a set that is none, nor a set together with anything else', $st === 1 && $st2 === 1 && $st3 === 1, [$st, $st2, $st3, $err]);
[$s, , $b] = $peek($pair[1] ?? '');
check('a peek into a set\'s code: both skins, and its set, for the gift', $s === 200 && ($b['skins'] ?? null) === ['golden-hour', 'blue-hour'] && ($b['set'] ?? '') === 'perfect-fit'
    && ($b['looks'] ?? null) === [] && ($b['skin_credits'] ?? null) === 0 && ($b['used'] ?? null) === 0, [$s, $b]);
$pair_owner = $b64(random_bytes(32));
$friend_owner = $b64(random_bytes(32));
[$s, , $b] = $redeem($pair[0] ?? '', $pair_owner);
[$s2, , $b2] = $redeem($pair[1] ?? '', $friend_owner);
check('each code redeems on its own, with the whole set', $s === 200 && $s2 === 200 && ($b['skins'] ?? null) === ['golden-hour', 'blue-hour'] && ($b['set'] ?? '') === 'perfect-fit'
    && ($b2['skins'] ?? null) === ['golden-hour', 'blue-hour'], [$b, $b2]);
[, , $b] = $peek($pair[1] ?? '');
[, , $b0] = $peek($pair[0] ?? '');
check('and counts its own installations', ($b['used'] ?? null) === 1 && ($b0['used'] ?? null) === 1, [$b, $b0]);
[$st, $out] = $cli(['issue', 'kofi-order-0406', 'credits:2']);
$set_credits = preg_match($code_re, $out, $m) === 1 ? $m[0] : '';
$redeem($set_credits, $pair_owner);
[$s, , $b] = $choose($set_credits, $pair_owner, 'golden-hour');
check('skins to choose never pick a matching skin: it comes only with its set', $s === 403 && ($b['code'] ?? '') === 'set', [$s, $b]);
[$s, , $b] = $choose($set_credits, $pair_owner, 'lone-star');
check('but any other skin', $s === 200 && ($b['skins'] ?? null) === ['lone-star'], [$s, $b]);
[$words] = $lib('return psrpt_looks_code_words(["plates" => ["aurora", "neon-sign"], "entrances" => ["spotlight"]], [], [], [], [], ["neon-sign" => ["name" => "Neon Sign"]], ["spotlight" => ["name" => "Spotlight"]]);', []);
check('a new code\'s e-mail names its nameplates and entrances', $words === 'the nameplate aurora, the nameplate Neon Sign, the entrance Spotlight', $words);
[$words] = $lib('$dir = psrpt_looks_setting("PSRPT_LOOKS_DIR", PSRPT_LOOKS_DIR); return psrpt_looks_code_words(["skins" => ["golden-hour", "blue-hour"], "set" => "perfect-fit"], [],'
    . ' psrpt_looks_skins_list($dir), [], psrpt_looks_sets_list($dir));', []);
check('a set\'s code in words for its e-mail', $words === 'the matching skins Perfect Fit (Golden Hour and Blue Hour)', $words);
[$made, $err] = $lib('$dir = psrpt_looks_setting("PSRPT_LOOKS_DIR", PSRPT_LOOKS_DIR); $made = psrpt_looks_set_codes_create($codes, $dir, "four-of-a-kind", "kofi-order-0407", $in[0]);'
    . ' return [$made, array_map(fn ($c) => json_decode((string) file_get_contents(psrpt_looks_code_file($codes, $c)), true), $made ?? [])];', [$mark('pair@example.com')]);
[$four, $records] = is_array($made) ? $made : [[], []];
check('the shop\'s webhook makes a set\'s codes with the order\'s mail mark, each with the whole set, even before it is out', count((array) $four) === 4 && count((array) $records) === 4
    && array_filter((array) $records, fn ($r) => ($r['set'] ?? '') !== 'four-of-a-kind' || ($r['skins'] ?? []) !== ['ace-of-hearts', 'ace-of-spades', 'ace-of-clubs', 'ace-of-diamonds']
        || ($r['mail'] ?? '') !== $mark('pair@example.com') || ($r['looks'] ?? null) !== [] || ($r['owners'] ?? null) !== []) === [], [$made, $err]);
[$s, , $b] = $peek(((array) $four)[0] ?? '');
check('a code of a set not out yet says nothing of it', $s === 200 && ($b['skins'] ?? null) === [] && !isset($b['set']) && strpos(json_encode($b), 'ace-of') === false, [$s, $b]);
[$none] = $lib('$dir = psrpt_looks_setting("PSRPT_LOOKS_DIR", PSRPT_LOOKS_DIR); return psrpt_looks_set_codes_create($codes, $dir, "odd-trio", "kofi-order-0408");', []);
check('and none for a set that is none', $none === null, $none);

// An earned skin, never sold (Kindred, of Bring your friends' set): listed as earned, without a Ko-fi item
// even when skins.json names one, never chosen with credits
$earned_skins = json_decode((string) file_get_contents($work . '/looks/skins.json'), true);
$earned_skins['skins'][] = ['id' => 'kindred', 'name' => 'Kindred', 'family' => 'friends', 'earned' => true, 'kofi' => 'ZZ99'];
$earned_skins['skins'][] = ['id' => 'half-earned', 'name' => 'Half Earned', 'family' => 'own', 'earned' => 'yes'];
file_put_contents($work . '/looks/skins.json', json_encode($earned_skins));
file_put_contents($work . '/looks/kindred.psrptskin', $skin_file('kindred'));
file_put_contents($work . '/looks/half-earned.psrptskin', $skin_file('half-earned'));
[$s, , $b] = call($url, 'GET', ['v' => '1']);
$listed = array_column($b['skins'] ?? [], null, 'id');
check('an earned skin is listed as earned, with no Ko-fi item', ($listed['kindred']['earned'] ?? null) === true && !isset($listed['kindred']['kofi'])
    && ($listed['kindred']['family'] ?? '') === 'friends', $listed['kindred'] ?? null);
check('only "earned": true makes one', isset($listed['half-earned']) && !isset($listed['half-earned']['earned']), $listed['half-earned'] ?? null);
[$s, , $b] = $choose($set_credits, $pair_owner, 'kindred');
check('skins to choose never pick an earned skin', $s === 403 && ($b['code'] ?? '') === 'earned', [$s, $b]);

// Purchases linked by e-mail (docs/kofi-link.md): a number to the orders' address links an installation,
// which then lists, uses and gives what the address bought, never seeing one of its codes
$lk = $mark('linker@example.com');
[$l1] = $lib('return psrpt_looks_code_create($codes, ["neon-night"], "kofi-order-0300", "", $in[0]);', [$lk]);
[$l2] = $lib('return psrpt_looks_code_create($codes, ["ember"], "kofi-order-0301", "", $in[0]);', [$lk]);
$l1 = (string) $l1;
$l2 = (string) $l2;
$linker = array_map(fn () => $b64(random_bytes(32)), range(0, 3));
$ref = fn (string $code): string => substr(hash('sha256', $code), 0, 16);
$find = fn (array $b, string $r): array => array_values(array_filter($b['purchases'] ?? [], fn ($p) => ($p['ref'] ?? '') === $r))[0] ?? [];
[$s, $raw] = $post(['action' => 'link', 'owner' => $linker[0], 'email' => 'bought-nothing@example.org']);
check('linking an address that bought nothing: the usual answer, and no e-mail', $s === 200 && $raw === '{"v":1,"ok":true}' && $mails() === [], [$s, $raw]);
[$s, $raw] = $post(['action' => 'link', 'owner' => $linker[0], 'email' => ' Linker@Example.com ']);
$sent = $mails();
$number = $number_in($sent[0] ?? []);
check('linking an address that bought: the same answer, and a number to it', $s === 200 && $raw === '{"v":1,"ok":true}' && count($sent) === 1
    && ($sent[0]['to'] ?? '') === 'Linker@Example.com' && $number !== '', $sent);
check('the link\'s number goes as HTML too, large in its box; the text says the same', $html_ok((string) ($sent[0]['html'] ?? ''))
    && strpos((string) $sent[0]['html'], '>' . $number . '</div>') !== false && strpos((string) $sent[0]['html'], 'Link your purchases') !== false
    && strpos((string) $sent[0]['text'], "\n    " . $number . "\n") !== false, $sent);
// A mailer of three parameters (a server set up before the HTML): the same e-mail, as text alone
touch($work . '/text-mailer');
[$s, $raw] = $post(['action' => 'link', 'owner' => $linker[0], 'email' => 'Linker@Example.com']);
$sent2 = $mails();
unlink($work . '/text-mailer');
check('a mailer of three parameters still gets the e-mail, as text alone', $s === 200 && count($sent2) === 1 && array_key_exists('html', $sent2[0]) && $sent2[0]['html'] === null
    && $number_in($sent2[0] ?? []) !== '', $sent2);
[$s, $raw] = $post(['action' => 'link', 'owner' => $linker[0], 'email' => ' Linker@Example.com ']);
$sent = $mails();
$number = $number_in($sent[0] ?? []);
check('the installation keeps a hash of the number, never the number or the address', !preg_match('/(?<![0-9])' . $number . '(?![0-9])/',
    (string) @file_get_contents($work . '/looks/codes/owners/' . $h($linker[0]) . '.linking'))
    && strpos((string) @file_get_contents($work . '/looks/codes/owners/' . $h($linker[0]) . '.linking'), 'example') === false);
[$s, , $b] = $post(['action' => 'purchases', 'owner' => $linker[0]]);
check('not linked before the number', $s === 404 && ($b['code'] ?? '') === 'not_linked', [$s, $b]);
[$s, , $b] = $post(['action' => 'link_confirm', 'owner' => $linker[1], 'number' => $number]);
check('the number links only the app it was asked for on', $s === 404 && ($b['code'] ?? '') === 'none', [$s, $b]);
[$s, , $b] = $post(['action' => 'link_confirm', 'owner' => $linker[0], 'number' => sprintf('%06d', ((int) $number + 1) % 1000000)]);
check('a wrong number, with the tries left', $s === 403 && ($b['code'] ?? '') === 'wrong' && ($b['left'] ?? 0) === 4, [$s, $b]);
[$s, , $b] = $post(['action' => 'link_confirm', 'owner' => $linker[0], 'number' => $number]);
check('the right number links, and lists what the address bought, without a code', $s === 200 && count($b['purchases'] ?? []) === 2
    && ($find($b, $ref($l1))['looks'] ?? null) === ['neon-night'] && ($find($b, $ref($l2))['used'] ?? -1) === 0
    && ($find($b, $ref($l2))['here'] ?? null) === false && strpos(json_encode($b), $l1) === false && strpos(json_encode($b), $l2) === false, $b);
check('the installation keeps the mark, never the address', strpos((string) @file_get_contents($work . '/looks/codes/owners/' . $h($linker[0]) . '.link'), $lk) !== false
    && strpos((string) @file_get_contents($work . '/looks/codes/owners/' . $h($linker[0]) . '.link'), 'example') === false);
[$s] = $post(['action' => 'link_confirm', 'owner' => $linker[0], 'number' => $number]);
check('a number links once', $s === 404, $s);
// Used here: as its code would be redeemed
[$s, , $b] = $post(['action' => 'use', 'owner' => $linker[0], 'ref' => $ref($l1)]);
check('use redeems a purchase here', $s === 200 && ($b['looks'] ?? null) === ['neon-night'], [$s, $b]);
[$s, , $b] = $post(['action' => 'purchases', 'owner' => $linker[0]]);
check('then it is here and in use', ($find($b, $ref($l1))['here'] ?? null) === true && ($find($b, $ref($l1))['used'] ?? 0) === 1, $b);
foreach (['another address\'s purchase' => $ref($plain), 'a malformed ref' => 'xyz', 'no ref' => ''] as $what => $bad) {
    [$s] = $post(['action' => 'use', 'owner' => $linker[0], 'ref' => $bad]);
    [$s2] = $post(['action' => 'give', 'owner' => $linker[0], 'ref' => $bad]);
    check("neither use nor give for $what", $s === 404 && $s2 === 404, [$s, $s2]);
}
[$s, , $b] = $post(['action' => 'use', 'owner' => $linker[1], 'ref' => $ref($l2)]);
check('nothing for an installation that is not linked', $s === 404 && ($b['code'] ?? '') === 'not_linked', [$s, $b]);
// Given: a new code for a purchase nobody uses yet; the code from the e-mail stops working
[$s, , $b] = $post(['action' => 'give', 'owner' => $linker[0], 'ref' => $ref($l1)]);
check('a purchase in use is not given', $s === 409 && ($b['code'] ?? '') === 'used', [$s, $b]);
[$s, , $b] = $post(['action' => 'give', 'owner' => $linker[0], 'ref' => $ref($l2)]);
$gift = (string) ($b['code'] ?? '');
check('an unused one is given as a new code', $s === 200 && preg_match('/^[2-9A-HJ-NP-Z]{4}(-[2-9A-HJ-NP-Z]{4}){3}$/', $gift) === 1
    && $gift !== $l2 && ($b['ref'] ?? '') === $ref($gift), [$s, $b]);
[$s, , $b] = $redeem($l2, $linker[3]);
check('the old code from the e-mail no longer works', $s === 410 && ($b['code'] ?? '') === 'replaced', [$s, $b]);
[$s, , $b] = $post(['action' => 'purchases', 'owner' => $linker[0]]);
check('the list has the gift, given, and no longer the old code', ($find($b, $ref($gift))['given'] ?? null) === true
    && $find($b, $ref($l2)) === [] && count($b['purchases'] ?? []) === 2, $b);
[$s, , $b] = $post(['action' => 'give', 'owner' => $linker[0], 'ref' => $ref($gift)]);
check('given before: not again without saying so', $s === 409 && ($b['code'] ?? '') === 'given', [$s, $b]);
[$s, , $b] = $redeem($gift, $linker[2]);
check('the friend opens the gift with the new code', $s === 200 && ($b['looks'] ?? null) === ['ember'], [$s, $b]);
[$s, , $b] = $post(['action' => 'give', 'owner' => $linker[0], 'ref' => $ref($gift), 'again' => '1']);
check('a gift opened is in use: not given again, even when asked', $s === 409 && ($b['code'] ?? '') === 'used', [$s, $b]);
// Gifts kept (docs/kofi-link.md): a code sent to a friend is marked as a gift; the friend keeps it with an e-mail
// address of their own, bought on Ko-fi or not, and may then get it anew, list it and move it as the buyer can
$given_rec = $record_of($gift);
check('give marks its new code as a gift', is_int($given_rec['gift'] ?? null) && !isset($given_rec['kept']), $given_rec);
$giver = $mark('giver@example.com');
[$g1] = $lib('return psrpt_looks_code_create($codes, ["neon-night"], "kofi-order-0310", "", $in[0]);', [$giver]);
[$g2] = $lib('return psrpt_looks_code_create($codes, ["ember"], "kofi-order-0311", "", $in[0]);', [$giver]);
[$g3] = $lib('return psrpt_looks_code_create($codes, ["ember"], "kofi-order-0312", "", $in[0]);', [$giver]);
$g1 = (string) $g1;
$g2 = (string) $g2;
$g3 = (string) $g3;
$friends = array_map(fn () => $b64(random_bytes(32)), range(0, 3));
[$s, $raw] = $post(['action' => 'gift', 'code' => 'not a code']);
check('gift wants a code', $s === 400, [$s, $raw]);
[$s, $raw] = $post(['action' => 'gift', 'code' => 'ABCD-EFGH-JKLM-NPQR']);
[$s2, $raw2] = $post(['action' => 'gift', 'code' => $g1]);
check('gift: the same answer for a code that is not known and one that is', $s === 200 && $s2 === 200 && $raw === $raw2 && $raw === '{"v":1,"ok":true}', [$raw, $raw2]);
check('the code is marked as a gift; nothing else changes', is_int($record_of($g1)['gift'] ?? null) && ($record_of($g1)['mail'] ?? '') === $giver
    && ($record_of($g1)['owners'] ?? []) === [], $record_of($g1));
[$s] = $redeem($g3, $friends[3]);
$post(['action' => 'gift', 'code' => $g3]);
check('a code somebody uses is never marked as a gift', $s === 200 && !isset($record_of($g3)['gift']), $record_of($g3));
[$s, , $b] = $redeem($g1, $friends[0]);
check('the friend opens it, linked to no address: nobody keeps it yet', $s === 200 && !isset($record_of($g1)['kept']), [$s, $b]);
[$s, $raw] = $post(['action' => 'link', 'owner' => $friends[1], 'email' => 'leo@example.org']);
check('an address that bought nothing, from an app with no gift to keep: no e-mail still', $s === 200 && $mails() === [], [$s, $raw]);
[$s, $raw] = $post(['action' => 'link', 'owner' => $friends[0], 'email' => ' Leo@Example.org ']);
$sent = $mails();
$number = $number_in($sent[0] ?? []);
check('from the app that opened a gift: a number goes to the address, though it bought nothing', $s === 200 && $raw === '{"v":1,"ok":true}'
    && count($sent) === 1 && ($sent[0]['to'] ?? '') === 'Leo@Example.org' && $number !== '', $sent);
check('that e-mail says it keeps the gifts safe, in text and HTML', strpos((string) ($sent[0]['html'] ?? ''), 'Keep your gifts safe') !== false
    && $html_ok((string) ($sent[0]['html'] ?? '')) && strpos((string) ($sent[0]['text'] ?? ''), 'keep the gifts') !== false, $sent);
$leo = $mark('leo@example.org');
[$s, , $b] = $post(['action' => 'link_confirm', 'owner' => $friends[0], 'number' => $number]);
$kept = $find($b, $ref($g1));
check('linked: the gift is kept with the friend\'s address and listed as a gift', $s === 200 && ($record_of($g1)['kept'] ?? '') === $leo
    && ($record_of($g1)['mail'] ?? '') === $giver && ($kept['gift'] ?? null) === true && ($kept['given'] ?? null) === false
    && ($kept['here'] ?? null) === true && count($b['purchases'] ?? []) === 1, $b);
$post(['action' => 'gift', 'code' => $g2]);
[$s, , $b] = $redeem($g2, $friends[0]);
check('a gift opened on a linked app is kept with its address at once', $s === 200 && ($record_of($g2)['kept'] ?? '') === $leo, $record_of($g2));
[$s, , $b] = $post(['action' => 'purchases', 'owner' => $linker[0]]);
check('the buyer\'s own purchases are never kept with the buyer\'s address', !isset($record_of($l1)['kept']) && !isset($record_of($gift)['kept']), [$record_of($l1), $record_of($gift)]);
[$plain_kept] = $lib('return psrpt_looks_code_create($codes, ["ember"], "kofi-order-0313", "", $in[0]);', [$giver]);
$plain_kept = (string) $plain_kept;
$redeem($plain_kept, $friends[0]);
check('a code that is no gift is never kept with another address', !isset($record_of($plain_kept)['kept']), $record_of($plain_kept));
// The giver links too: the gifts are still the giver's purchases, given
$giver_app = $b64(random_bytes(32));
$post(['action' => 'link', 'owner' => $giver_app, 'email' => 'giver@example.com']);
$giver_number = $number_in($mails()[0] ?? []);
[$s, , $b] = $post(['action' => 'link_confirm', 'owner' => $giver_app, 'number' => $giver_number]);
check('for the buyer it stays a purchase, given', $s === 200 && ($find($b, $ref($g1))['given'] ?? null) === true && !isset($find($b, $ref($g1))['gift']), $b);
// Nobody finds out which address bought: whoever asks and then types numbers hears the same of one that did and one
// that did not, down to the last byte, also once the day's e-mails are used up. And a number that came stops
// working with the next question, whatever that one was about
$quiet = $mark('quiet@example.com');
[$q1] = $lib('return psrpt_looks_code_create($codes, ["ember"], "kofi-order-0350", "", $in[0]);', [$quiet]);
$q1 = (string) $q1;
$own_mark = $mark('asker@example.org');
$lib('return psrpt_looks_code_create($codes, ["ember"], "kofi-order-0351", "", $in[0]);', [$own_mark]);
$hear = function (string $what, string $email, array $with, array $confirm_with) use ($post, $mails, $number_in): array {
    $said = [];
    $sent = 0;
    // More questions than e-mails a day, wrong numbers in between until none is left, and one more
    foreach ([1, 1, 2, 6, 1, 1, 1] as $guesses) {
        [$s, $raw] = $post(['action' => $what, 'email' => $email] + $with);
        $said[] = [$s, $raw];
        $number = $number_in(($mails()[0] ?? []));
        $sent += $number !== '' ? 1 : 0;
        for ($i = 0; $i < $guesses; $i++) {
            [$s, $raw] = $post(['action' => $what . '_confirm', 'number' => $number === '000000' ? '000001' : '000000'] + $confirm_with);
            $said[] = [$s, $raw];
        }
    }
    return [$said, $sent];
};
foreach (['link' => [], 'move' => ['code' => $q1]] as $what => $more) {
    $askers = [$b64(random_bytes(32)), $b64(random_bytes(32))];
    [$buyer, $sent] = $hear($what, 'quiet@example.com', ['owner' => $askers[0]] + $more, ['owner' => $askers[0]] + $more);
    [$stranger, $sent2] = $hear($what, 'stranger@example.org', ['owner' => $askers[1]] + $more, ['owner' => $askers[1]] + $more);
    check("$what: the buyer's address got its e-mails, up to the day's limit", $sent === ($what === 'link' ? 3 : 5), $sent);
    check("$what: a stranger's got none", $sent2 === 0, $sent2);
    check("$what: the same answers for both", $buyer === $stranger, [$buyer, $stranger]);
    check("$what: and they are the ones the apps know", $buyer[1][0] === 403 && json_decode($buyer[1][1], true)['code'] === 'wrong' && json_decode($buyer[1][1], true)['left'] === 4
        && in_array('tries', array_map(fn ($a) => json_decode($a[1], true)['code'] ?? '', $buyer), true)
        && in_array('none', array_map(fn ($a) => json_decode($a[1], true)['code'] ?? '', $buyer), true), $buyer);
}
$worked = [];
foreach (['quiet@example.com', 'stranger@example.org'] as $i => $about) {
    $asker = $b64(random_bytes(32));
    $post(['action' => 'link', 'owner' => $asker, 'email' => 'asker@example.org']);
    $mine = $number_in($mails()[0] ?? []);
    $post(['action' => 'link', 'owner' => $asker, 'email' => $about]);
    $mails();
    [$s, $raw] = $post(['action' => 'link_confirm', 'owner' => $asker, 'number' => $mine]);
    $worked[] = [$mine !== '', $s, $raw];
}
check('one\'s own number says nothing about another address either', $worked[0] === $worked[1] && $worked[0][0] && $worked[0][1] === 403, $worked);
$kept = (string) @file_get_contents($work . '/looks/codes/owners/' . $h($asker) . '.linking');
check('of an address that bought nothing, nothing is kept', $kept !== '' && strpos($kept, $mark('stranger@example.org')) === false);

// The friend loses everything: their address gets the gifts anew, and the app they still have keeps them
[$s] = $post(['action' => 'lost', 'email' => 'leo@example.org']);
$sent = $mails();
$anew = $codes_in((string) ($sent[0]['text'] ?? ''));
check('lost with the friend\'s address: a new code for each gift kept', $s === 200 && count($sent) === 1 && count($anew) === 2
    && !in_array($g1, $anew, true) && !in_array($g2, $anew, true) && strpos((string) ($sent[0]['text'] ?? ''), 'keeps as a gift') !== false, $sent);
[$s, , $b] = $redeem($g1, $friends[2]);
check('the old code no longer works', $s === 410 && ($b['code'] ?? '') === 'replaced', [$s, $b]);
$new_rec = $record_of($anew[0]);
check('the new code is still the buyer\'s and still kept by the friend', ($new_rec['kept'] ?? '') === $leo && ($new_rec['mail'] ?? '') === $giver
    && in_array($h($friends[0]), $new_rec['owners'] ?? [], true), $new_rec);
[$s, , $b] = $redeem($anew[0], $friends[2]);
check('the friend\'s new device opens the gift with the new code', $s === 200, [$s, $b]);
// And moves it with their own address
[$s] = $post(['action' => 'move', 'code' => $anew[1], 'owner' => $friends[3], 'email' => 'leo@example.org']);
check('the friend\'s address may move a gift it keeps', $s === 200 && count($mails()) === 1 && isset($record_of($anew[1])['move']), $record_of($anew[1]));
[$s] = $post(['action' => 'move', 'code' => $anew[1], 'owner' => $friends[3], 'email' => 'somebody@example.org']);
check('another address may not', count($mails()) === 0, $s);

// A gift by its code (the gift's card, "Keep it safe"): also one sent by an app before gifts were marked, when
// this installation opened it; keep for an installation linked already
[$g4] = $lib('return psrpt_looks_code_create($codes, ["ember"], "kofi-order-0314", "", $in[0]);', [$giver]);
[$g5] = $lib('return psrpt_looks_code_create($codes, ["ember"], "kofi-order-0315", "", $in[0]);', [$giver]);
[$g6] = $lib('return psrpt_looks_code_create($codes, ["ember"], "kofi-order-0316", "", $in[0]);', [$giver]);
$g4 = (string) $g4;
$g5 = (string) $g5;
$g6 = (string) $g6;
$mia = $b64(random_bytes(32));
[$s] = $post(['action' => 'link', 'owner' => $mia, 'email' => 'mia@example.org', 'gift' => $g4]);
check('a gift\'s code not opened here and never marked: no e-mail', $s === 200 && $mails() === [], $s);
$redeem($g4, $mia);
[$s] = $post(['action' => 'link', 'owner' => $mia, 'email' => 'mia@example.org', 'gift' => $g4]);
$mia_number = $number_in($mails()[0] ?? []);
check('opened here, though never marked: a number to an address that bought nothing', $s === 200 && $mia_number !== '', $mia_number);
[$s, , $b] = $post(['action' => 'link_confirm', 'owner' => $mia, 'number' => $mia_number]);
check('linked: that gift is kept with it', $s === 200 && ($record_of($g4)['kept'] ?? '') === $mark('mia@example.org')
    && ($find($b, $ref($g4))['gift'] ?? null) === true, [$record_of($g4), $b]);
[$s, , $b] = $post(['action' => 'keep', 'owner' => $friends[1], 'code' => $g5]);
check('keep wants a linked installation', $s === 404 && ($b['code'] ?? '') === 'not_linked', [$s, $b]);
[$s, , $b] = $post(['action' => 'keep', 'owner' => $friends[0], 'code' => $g5]);
check('keep: a code that is no gift and was not opened here stays as it is', $s === 200 && ($b['kept'] ?? null) === false && !isset($record_of($g5)['kept']), [$s, $b]);
$redeem($g5, $friends[0]);
check('opened on a linked app but never marked: not kept by itself', !isset($record_of($g5)['kept']), $record_of($g5));
[$s, , $b] = $post(['action' => 'keep', 'owner' => $friends[0], 'code' => $g5]);
check('keep: kept with the linked address', $s === 200 && ($b['kept'] ?? null) === true && ($record_of($g5)['kept'] ?? '') === $leo, [$s, $b]);
[$s, , $b] = $post(['action' => 'keep', 'owner' => $mia, 'code' => $g5]);
check('a gift kept is never kept by another address', ($b['kept'] ?? null) === false && ($record_of($g5)['kept'] ?? '') === $leo, $b);
$redeem($g6, $giver_app);
[$s, , $b] = $post(['action' => 'keep', 'owner' => $giver_app, 'code' => $g6]);
check('the buyer\'s own code: safe with its address already, never kept by it', ($b['kept'] ?? null) === true && !isset($record_of($g6)['kept']), [$b, $record_of($g6)]);
[$s, , $b] = $post(['action' => 'keep', 'owner' => $friends[0], 'code' => 'not a code']);
check('keep wants a code', $s === 400, [$s, $b]);

// Any four skins used through the link, without its code: chosen by the purchase's ref
[$l4] = $lib('return psrpt_looks_code_create($codes, [], "kofi-order-0302", "", $in[0], [], 4);', [$lk]);
$l4 = (string) $l4;
[$s, , $b] = $post(['action' => 'use', 'owner' => $linker[0], 'ref' => $ref($l4)]);
check('any four used through the link', $s === 200 && ($b['skin_credits'] ?? null) === 4, [$s, $b]);
[$s, , $b] = $post(['action' => 'choose', 'owner' => $linker[0], 'ref' => $ref($l4), 'skin' => 'walnut']);
check('and chosen by its ref', $s === 200 && ($b['skins'] ?? null) === ['walnut'] && ($b['skin_credits'] ?? null) === 3, [$s, $b]);
[$s] = $post(['action' => 'choose', 'owner' => $linker[1], 'ref' => $ref($l4), 'skin' => 'walnut']);
check('not by an installation that is not linked', $s === 404, $s);
// Unlinked, and released (a computer sold): no more purchases there; what it uses stays
[$s] = $post(['action' => 'unlink', 'owner' => $linker[0]]);
[$s2, , $b2] = $post(['action' => 'purchases', 'owner' => $linker[0]]);
[$s3, , $b3] = $own('neon-night', $linker[0]);
check('unlinked: no purchases, what it uses stays', $s === 200 && $s2 === 404 && $s3 === 200, [$s, $s2, $s3]);
touch($work . '/no-mailer');
[$s, , $b] = $post(['action' => 'link', 'owner' => $linker[0], 'email' => 'linker@example.com']);
[$s2, , $b2] = $post(['action' => 'link_confirm', 'owner' => $linker[0], 'number' => '123456']);
check('without a mailer, link and link_confirm answer 501', $s === 501 && $s2 === 501 && ($b['code'] ?? '') === 'unavailable', [$s, $b, $s2]);
unlink($work . '/no-mailer');

// The supporter's proof (action=proof with the key): what a guest shows a host for the heart next to
// its name instead of the key, which opens the relay, the room links and the looks and so never goes
// to another player. Bound to the installation, until the key runs out, with no id of the key's.
$proof_pair = sodium_crypto_sign_keypair();
file_put_contents($work . '/proof.key', $b64(sodium_crypto_sign_secretkey($proof_pair)));
$proof_pub = sodium_crypto_sign_publickey($proof_pair);
$inst = $b64(sodium_crypto_sign_publickey(sodium_crypto_sign_keypair()));
$proof_owner = $b64(random_bytes(32));
$key_exp = time() + 3600;
$supporter_key = $key('b2b2b2b2b2b2b2b2', $key_exp);
$proofs_of = function ($answer) use ($proof_pub): array {
    $items = [];
    foreach ((array) (is_array($answer) ? ($answer['proofs'] ?? []) : []) as $p) {
        $parts = explode('.', substr((string) $p, 9));
        $payload = (string) base64_decode(strtr($parts[0] ?? '', '-_', '+/'));
        $sig = (string) base64_decode(strtr($parts[1] ?? '', '-_', '+/'));
        $data = json_decode($payload, true);
        if (strncmp((string) $p, 'psrpt-o1.', 9) === 0 && is_array($data) && strlen($sig) === SODIUM_CRYPTO_SIGN_BYTES
            && sodium_crypto_sign_verify_detached($sig, $payload, $proof_pub)) {
            $items[$data['item']] = ['payload' => $payload] + $data;
        }
    }
    return $items;
};
$prove = fn (array $more) => call($url, 'POST', ['v' => '1', 'action' => 'proof', 'owner' => $proof_owner, 'inst' => $inst] + $more);
[$s, , $b] = $prove(['key' => $supporter_key]);
$items = $proofs_of($b);
$mine = $items['supporter:project'] ?? [];
check('a supporter gets the supporter\'s proof, signed by the proof key', $s === 200 && $mine !== [], [$s, $b]);
check('bound to the installation, until the key runs out', ($mine['inst'] ?? '') === $inst && ($mine['exp'] ?? 0) === $key_exp, $mine);
check('written exactly as coplay reads it, with no id of the key',
    preg_match('/^\{"v":1,"inst":"[A-Za-z0-9_-]{43}","item":"supporter:project","iat":[0-9]+,"exp":[0-9]+\}$/', (string) ($mine['payload'] ?? '')) === 1
    && strpos(json_encode($b), 'b2b2b2b2') === false, $mine);
[$s, , $b] = $prove([]);
check('without the key no supporter\'s proof', $s === 200 && !isset($proofs_of($b)['supporter:project']) && !isset($b['supporter']), [$s, $b]);
foreach (['run out' => [$key('b2b2b2b2b2b2b2b2', time() - 10), 'this key has run out'],
    'withdrawn' => [$key('c3c3c3c3c3c3c3c3', time() + 3600), 'this key was withdrawn'],
    'forged' => [$key('b2b2b2b2b2b2b2b2', time() + 3600, sodium_crypto_sign_secretkey(sodium_crypto_sign_keypair())), 'this key was not made by the project']]
    as $what => [$bad, $why]) {
    [$s, , $b] = $prove(['key' => $bad]);
    check("none for a key that is $what, and why", $s === 200 && !isset($proofs_of($b)['supporter:project']) && ($b['supporter'] ?? '') === $why, [$s, $b]);
}
[$s, , $b] = call($url, 'POST', ['v' => '1', 'action' => 'proof', 'owner' => $proof_owner, 'key' => $supporter_key,
    'inst' => $b64(sodium_crypto_sign_publickey(sodium_crypto_sign_keypair()))]);
check('not for another installation of the same token', $s === 403 && ($b['code'] ?? '') === 'other_installation', [$s, $b]);

// Emote packs (emotes.json; their pictures and sounds in signed files, <id>.psrptemote): listed for the
// apps' "Get it" and their files, a code holds them as "emotes", and each one owned is an ownership proof
// "emote:<id>" a guest shows a host
file_put_contents($work . '/looks/emotes.json', json_encode(['emotes' => [
    ['id' => 'neon', 'name' => 'Neon Nights', 'kofi' => 'abc123def0', 'version' => 2],
    ['id' => 'pixel', 'name' => 'Pixel Party', 'from' => gmdate('Y-m-d', time() + 86400 * 3)],
    ['id' => 'free', 'name' => 'Everybody\'s'],
    ['id' => '../up', 'name' => 'Escape'],
]]));
[$s, , $b] = call($url, 'GET', ['v' => '1']);
check('the list names the released emote packs, never a later one, the free one or a broken id', $s === 200
    && ($b['emotes'] ?? null) === [['id' => 'neon', 'name' => 'Neon Nights', 'kofi' => 'abc123def0', 'version' => 2]], [$s, $b['emotes'] ?? null]);
[$s] = call($url, 'GET', ['v' => '1', 'emote' => 'neon']);
check('no file for a pack whose file is not there yet', $s === 404, $s);
$pack_file = "PSEM\x01" . str_repeat("\x07", 64) . "\x00\x00\x10\x00" . random_bytes(500);
file_put_contents($work . '/looks/neon.psrptemote', $pack_file);
file_put_contents($work . '/looks/pixel.psrptemote', $pack_file);
[$s, , $b] = call($url, 'GET', ['v' => '1']);
check('with its file, the pack says how large it is', $s === 200
    && ($b['emotes'] ?? null) === [['id' => 'neon', 'name' => 'Neon Nights', 'kofi' => 'abc123def0', 'version' => 2, 'size' => strlen($pack_file)]], [$s, $b['emotes'] ?? null]);
[$s, $raw, , $type] = call($url, 'GET', ['v' => '1', 'emote' => 'neon']);
check('a released pack\'s file goes to anybody, as it is', $s === 200 && $raw === $pack_file && strpos((string) $type, 'application/octet-stream') === 0, [$s, $type]);
[$s] = call($url, 'GET', ['v' => '1', 'emote' => 'pixel']);
[$s2] = call($url, 'GET', ['v' => '1', 'emote' => '../neon']);
[$s3] = call($url, 'GET', ['v' => '1', 'emote' => 'free']);
check('never a pack before its day, another folder or the free one', $s === 404 && $s2 === 404 && $s3 === 404, [$s, $s2, $s3]);
unlink($work . '/looks/pixel.psrptemote');
[$st, $out, $err] = $cli(['issue', 'kofi-order-0401', 'emote:neon']);
check('the operator issues a code for an emote pack', $st === 0 && preg_match($code_re, $out, $m) === 1 && strpos($out, 'emotes neon') !== false, [$st, $out, $err]);
$code_emotes = $m[0] ?? '';
[$st, $out] = $cli(['issue', 'kofi-order-0402', 'neon-night', 'emote:neon', 'emote:neon']);
check('with a look, the pack once', $st === 0 && preg_match($code_re, $out, $m) === 1, [$st, $out]);
$code_look_emotes = $m[0] ?? '';
[$st, , $err] = $cli(['issue', 'kofi-order-0403', 'emote:gold']);
[$st2] = $cli(['issue', 'kofi-order-0404', 'emote:free']);
check('no code for a pack emotes.json does not have, nor for the free one', $st === 1 && $st2 === 1 && strpos($err, 'emote:<id>') !== false, [$st, $st2, $err]);
[$s, , $b] = call($url, 'POST', ['v' => '1', 'action' => 'peek', 'code' => $code_look_emotes]);
check('a peek says which packs a code holds', $s === 200 && ($b['emotes'] ?? null) === ['neon'] && ($b['looks'] ?? null) === ['neon-night'], [$s, $b]);
$emote_inst = $b64(sodium_crypto_sign_publickey(sodium_crypto_sign_keypair()));
$emote_owner = $b64(random_bytes(32));
[$s, , $b] = call($url, 'POST', ['v' => '1', 'action' => 'redeem', 'code' => $code_emotes, 'owner' => $emote_owner, 'inst' => $emote_inst]);
$items = $proofs_of($b);
check('a code of a pack alone works: redeemed, it says the pack, with its proof', $s === 200 && ($b['emotes'] ?? null) === ['neon']
    && ($b['looks'] ?? null) === [] && isset($items['emote:neon']) && count($items) === 1, [$s, $b]);
check('the pack\'s proof written exactly as coplay reads it, for this installation',
    preg_match('/^\{"v":1,"inst":"[A-Za-z0-9_-]{43}","item":"emote:neon","iat":[0-9]+,"exp":[0-9]+\}$/', (string) ($items['emote:neon']['payload'] ?? '')) === 1
    && ($items['emote:neon']['inst'] ?? '') === $emote_inst, $items);
[$s, , $b] = call($url, 'POST', ['v' => '1', 'action' => 'proof', 'owner' => $emote_owner, 'inst' => $emote_inst]);
check('and again whenever the app asks for its proofs', $s === 200 && isset($proofs_of($b)['emote:neon']), [$s, $b]);
[$s, , $b] = call($url, 'POST', ['v' => '1', 'action' => 'proof', 'owner' => $proof_owner, 'inst' => $inst, 'key' => $supporter_key]);
check('a supporter gets no pack\'s proof: the supporter\'s proof covers every pack', $s === 200 && isset($proofs_of($b)['supporter:project'])
    && !array_filter(array_keys($proofs_of($b)), fn ($i) => strncmp($i, 'emote:', 6) === 0), [$s, $b]);
unlink($work . '/looks/emotes.json');
[$s, , $b] = call($url, 'GET', ['v' => '1']);
check('without emotes.json the list has none', $s === 200 && ($b['emotes'] ?? null) === [], [$s, $b['emotes'] ?? null]);
[$s] = call($url, 'GET', ['v' => '1', 'emote' => 'neon']);
check('nor a file', $s === 404, $s);
unlink($work . '/looks/neon.psrptemote');
unlink($work . '/proof.key');

// The page for web browsers (PSRPT_LOOKS_ORIGINS): the list, a skin, redeem, peek, choose, renew, its linked purchases and its proofs; nothing else
touch($work . '/page-origins');
$page = ['Origin: https://play.gamernova.net'];
$cors = function (string $method, array $fields, array $headers) use ($url): array {
    $context = stream_context_create(['http' => ['method' => $method, 'ignore_errors' => true, 'timeout' => 10,
        'header' => implode("\r\n", array_merge(['Content-Type: application/x-www-form-urlencoded'], $headers)),
        'content' => $method === 'POST' ? http_build_query($fields) : '']]);
    $stream = @fopen($method === 'GET' ? $url . '?' . http_build_query($fields) : $url, 'r', false, $context);
    $head = $stream ? implode("\n", stream_get_meta_data($stream)['wrapper_data'] ?? []) : '';
    if ($stream) {
        fclose($stream);
    }
    preg_match('/^HTTP\/\S+\s+([0-9]{3})/', $head, $m);
    return [(int) ($m[1] ?? 0), $head];
};
[$s, $head] = $cors('GET', ['v' => '1'], $page);
check('the page gets the list, with its origin allowed', $s === 200 && stripos($head, 'Access-Control-Allow-Origin: https://play.gamernova.net') !== false, $head);
[$s, $head] = $cors('GET', ['v' => '1', 'skin' => 'walnut'], ['Origin: https://crypto90.github.io']);
check('and a skin, also on its other address', $s === 200 && stripos($head, 'Access-Control-Allow-Origin: https://crypto90.github.io') !== false, $head);
$page_owner = $b64(random_bytes(32));
[$s, $head] = $cors('POST', ['v' => '1', 'action' => 'redeem', 'code' => $code_skin, 'owner' => $page_owner], $page);
check('and redeems', $s === 200 && stripos($head, 'Access-Control-Allow-Origin') !== false, $head);
[$s, $head] = $cors('POST', ['v' => '1', 'action' => 'peek', 'code' => $code_skin], $page);
check('and peeks into a code, for a gift', $s === 200 && stripos($head, 'Access-Control-Allow-Origin') !== false, $head);
[$s, $head] = $cors('POST', ['v' => '1', 'action' => 'purchases', 'owner' => $page_owner], $page);
check('and asks for its linked purchases, to give them', $s === 404 && stripos($head, 'Access-Control-Allow-Origin') !== false, $head);
[$s, $head] = $cors('POST', ['v' => '1', 'action' => 'proof', 'owner' => $page_owner, 'inst' => $inst], $page);
check('and asks for its proofs, for a supporter\'s heart (none from a server without a proof key)',
    $s === 503 && stripos($head, 'Access-Control-Allow-Origin') !== false, $head);
[$s] = $cors('POST', ['v' => '1', 'action' => 'get', 'id' => 'neon-night', 'key' => $ann], $page);
check('but never a pack', $s === 403);
[$s, $head] = $cors('GET', ['v' => '1', 'preview' => 'neon-night'], $page);
check('and a look\'s preview, for its shop', $s === 200 && stripos($head, 'Access-Control-Allow-Origin') !== false, $head);
[$s, $head] = $cors('GET', ['v' => '1', 'preview' => 'neon-night', 'show' => 'music'], $page);
check('and its shows', $s === 200 && stripos($head, 'Access-Control-Allow-Origin') !== false, $head);
[$s] = $cors('POST', ['v' => '1', 'action' => 'release', 'owner' => $page_owner], $page);
check('nor anything else', $s === 403);
[$s] = $cors('GET', ['v' => '1'], ['Origin: https://evil.example']);
check('another page gets nothing', $s === 403);
[$s, $head] = $cors('GET', ['v' => '1'], []);
check('the app, without an Origin, gets no such header', $s === 200 && stripos($head, 'Access-Control-Allow-Origin') === false, $head);
unlink($work . '/page-origins');

// Web pages are refused, whatever they ask
[$s] = call($url, 'GET', ['v' => '1'], ['Origin: https://play.gamernova.net']);
check('a web page is refused', $s === 403, $s);
[$s, $raw] = call($url, 'POST', ['v' => '1', 'action' => 'get', 'id' => 'neon-night', 'key' => $ann], ['Origin: https://evil.example']);
check('also with a valid key', $s === 403 && $raw !== $pack, $s);

// Nameplates (docs/controller-skins.md "Nameplates"): a code of them, its proofs "plate:<id>"; and
// Bring your friends (docs/friends.md): an invite code, new friends' installations vouching once
// each, from two networks over two days, and the Kindred set as one code linked to the inviter
file_put_contents($work . '/proof.key', $b64(sodium_crypto_sign_secretkey($proof_pair)));
// Every nameplate as data (plates.json): a look's own out with its look, never before it, any other on
// its "from"; only well-formed; and its decoration's pictures (coplay/nameplateart.h) to anybody, once out
file_put_contents($work . '/looks/plates.json', json_encode(['plates' => [
    ['id' => 'neon-night', 'name' => 'Neon Night', 'look' => 'neon-night', 'art' => 2, 'ring' => ['#ff2bd6', '#00f2ff'],
        'glow' => 'rgba(0, 242, 255, 0.6)', 'text' => ['#ffffff', '#ff6be3'], 'accent' => ['#ff2bd6', 'javascript:x'], 'deco' => 'steam'],
    ['id' => 'later', 'name' => 'Later', 'look' => 'later', 'art' => 1, 'ring' => ['#111111', '#222222'], 'glow' => '#333333',
        'text' => ['#444444', '#555555']],
    ['id' => 'broken', 'name' => 'Broken', 'ring' => ['red'], 'glow' => '#333333', 'text' => ['#444444', '#555555']],
    ['id' => 'aurora', 'name' => 'Aurora', 'style' => 'squares', 'art' => 1, 'ring' => ['#111111', '#222222'], 'glow' => '#333333',
        'text' => ['#444444', '#555555']],
    ['id' => 'tomorrow', 'name' => 'Tomorrow', 'from' => gmdate('Y-m-d', time() + 2 * 86400), 'ring' => ['#111111', '#222222'],
        'glow' => '#333333', 'text' => ['#444444', '#555555']],
]]));
file_put_contents($work . '/looks/neon-night.psrptplate', 'PSPL base of neon-night');
file_put_contents($work . '/looks/neon-night.large.psrptplate', 'PSPL large of neon-night');
file_put_contents($work . '/looks/later.psrptplate', 'PSPL base of later');
[$s, , $b] = call($url, 'GET', ['v' => '1']);
$served = array_column($b['plates'] ?? [], null, 'id');
check('every nameplate out is listed, as data: a look\'s own with its look, the apps\' own at once, none before its day',
    array_keys($served) === ['neon-night', 'aurora'], $b['plates'] ?? null);
check('a nameplate\'s numbers, its style and its pictures\' version, nothing else', ($served['neon-night']['accent'] ?? []) === ['#ff2bd6']
    && ($served['neon-night']['art'] ?? 0) === 2 && ($served['neon-night']['style'] ?? null) === '' && !isset($served['neon-night']['deco'])
    && ($served['aurora']['style'] ?? '') === 'squares' && !isset($served['aurora']['art']), $served);
[$s, $raw] = call($url, 'GET', ['v' => '1', 'plate' => 'neon-night', 'part' => 'base']);
check('a nameplate\'s pictures, to anybody once it is out', $s === 200 && $raw === 'PSPL base of neon-night', [$s, $raw]);
[$s, $raw] = call($url, 'GET', ['v' => '1', 'plate' => 'neon-night', 'part' => 'large']);
check('and its large sheet', $s === 200 && $raw === 'PSPL large of neon-night', [$s, $raw]);
[$s] = call($url, 'GET', ['v' => '1', 'plate' => 'later', 'part' => 'base']);
[$s2] = call($url, 'GET', ['v' => '1', 'plate' => 'aurora']);
[$s3] = call($url, 'GET', ['v' => '1', 'plate' => '../neon-night']);
check('never before its look is out, none without its file, nothing of another form', $s === 404 && $s2 === 404 && $s3 === 404, [$s, $s2, $s3]);
[$st, $out] = $cli(['issue', 'kofi-plate-0003', 'plate:neon-night']);
check('a code for a look\'s own nameplate once it is out', $st === 0 && strpos($out, 'nameplate neon-night') !== false, [$st, $out]);
[$st] = $cli(['issue', 'kofi-plate-0004', 'plate:later']);
check('not before its look', $st === 1, $st);
[$st, $out, $err] = $cli(['issue', 'kofi-plate-0001', 'plate:aurora', 'plate:imp']);
check('the operator issues a code for nameplates', $st === 0 && preg_match($code_re, $out, $m) === 1 && strpos($out, 'nameplate aurora') !== false, [$st, $out, $err]);
$plate_code = $m[0] ?? '';
[$st, , $err] = $cli(['issue', 'kofi-plate-0002', 'plate:nope']);
check('not a nameplate there is none of', $st === 1, [$st, $err]);
$plate_owner = $b64(random_bytes(32));
$plate_inst = $b64(sodium_crypto_sign_publickey(sodium_crypto_sign_keypair()));
[$s, , $b] = call($url, 'POST', ['v' => '1', 'action' => 'redeem', 'code' => $plate_code, 'owner' => $plate_owner, 'inst' => $plate_inst]);
$items = $proofs_of($b);
check('redeemed, it names its nameplates and proves each', $s === 200 && ($b['plates'] ?? null) === ['aurora', 'imp']
    && isset($items['plate:aurora'], $items['plate:imp']) && ($items['plate:aurora']['inst'] ?? '') === $plate_inst, [$s, $b]);
[$s, , $b] = call($url, 'POST', ['v' => '1', 'action' => 'proof', 'owner' => $plate_owner, 'inst' => $plate_inst]);
check('and its proofs come again with action=proof', $s === 200 && isset($proofs_of($b)['plate:aurora']), [$s, $b]);

// A look's full set on Ko-fi: its own pieces found by its id, and a code that holds them all
file_put_contents($work . '/looks/emotes.json', json_encode(['emotes' => [
    ['id' => 'neon-signs', 'name' => 'Neon Signs', 'look' => 'neon-night', 'version' => 1],
    ['id' => 'kindred', 'name' => 'Kindred', 'look' => 'kindred', 'earned' => true, 'version' => 1],
]]));
file_put_contents($work . '/looks/entrances.json', json_encode(['entrances' => [['id' => 'neon-arrival', 'look' => 'neon-night']]]));
[$pieces] = $lib('return [psrpt_looks_look_pieces(psrpt_looks_setting("PSRPT_LOOKS_DIR", PSRPT_LOOKS_DIR), "neon-night"),
    psrpt_looks_look_pieces(psrpt_looks_setting("PSRPT_LOOKS_DIR", PSRPT_LOOKS_DIR), "ember"),
    psrpt_looks_look_pieces(psrpt_looks_setting("PSRPT_LOOKS_DIR", PSRPT_LOOKS_DIR), "kindred"),
    psrpt_looks_look_pieces(psrpt_looks_setting("PSRPT_LOOKS_DIR", PSRPT_LOOKS_DIR), "arctic")];');
check('a look\'s own pieces: its nameplate, emote pack and entrance by its id', ($pieces[0] ?? null) === ['plate' => 'neon-night', 'emotes' => 'neon-signs', 'entrance' => 'neon-arrival'], $pieces);
check('a look whose nameplate is a built-in one of its id (Ember)', ($pieces[1] ?? null) === ['plate' => 'ember', 'emotes' => '', 'entrance' => ''], $pieces);
check('never an earned look\'s pieces, and none for a look without them', ($pieces[2] ?? null) === ['plate' => '', 'emotes' => '', 'entrance' => '']
    && ($pieces[3] ?? null) === ['plate' => '', 'emotes' => '', 'entrance' => ''], $pieces);
[$set_code] = $lib('return psrpt_looks_code_create($codes, ["neon-night"], "kofi-order-set-1", "", "", ["night-drive"], 0, ["neon-signs"], ["neon-night", "not a plate!"], ["neon-arrival"]);');
$set_files = glob($work . '/looks/codes/*.json') ?: [];
$set_found = null;
foreach ($set_files as $f) {
    $rec = json_decode((string) file_get_contents($f), true);
    if (is_array($rec) && ($rec['order'] ?? '') === hash('sha256', 'kofi-order-set-1')) {
        $set_found = $rec;
    }
}
check('a full set\'s code holds the look, its skin, emote pack, nameplate and entrance', is_array($set_found)
    && ($set_found['looks'] ?? null) === ['neon-night'] && ($set_found['skins'] ?? null) === ['night-drive'] && ($set_found['emotes'] ?? null) === ['neon-signs']
    && ($set_found['plates'] ?? null) === ['neon-night'] && ($set_found['entrances'] ?? null) === ['neon-arrival'], $set_found);
[$st, $out] = $cli(['issue', 'kofi-set-0002', 'neon-night', 'entrance:neon-arrival', 'credits:2']);
check('by hand too: an entrance of entrances.json, with a look and skins to choose', $st === 0 && strpos($out, 'entrance neon-arrival') !== false
    && strpos($out, '2 skin(s) to choose') !== false, [$st, $out]);
[$st] = $cli(['issue', 'kofi-set-0003', 'entrance:nope']);
check('not an entrance there is none of', $st === 1, $st);
[$s, , $b] = call($url, 'GET', ['v' => '1']);
check('the list names a look\'s own pack\'s look, and an earned pack as earned', $s === 200
    && ($b['emotes'] ?? null) === [['id' => 'neon-signs', 'name' => 'Neon Signs', 'kofi' => '', 'version' => 1, 'look' => 'neon-night'],
        ['id' => 'kindred', 'name' => 'Kindred', 'kofi' => '', 'version' => 1, 'look' => 'kindred', 'earned' => true]], [$s, $b['emotes'] ?? null]);
[$s, , $b] = call($url, 'POST', ['v' => '1', 'action' => 'peek', 'code' => (string) $set_code]);
check('peek names a full set\'s emote pack, nameplate and entrance too (for gifts)', $s === 200 && ($b['emotes'] ?? null) === ['neon-signs']
    && ($b['plates'] ?? null) === ['neon-night'] && ($b['entrances'] ?? null) === ['neon-arrival'], [$s, $b]);
// Entrances (docs/entrances.md; their drawings and sounds in signed files, <id>.psrptentrance): listed for
// the apps' choice and their files, Pop in never, a look's own with its look; each one a code holds is an
// ownership proof "entrance:<id>" a guest's Hello carries
file_put_contents($work . '/looks/entrances.json', json_encode(['entrances' => [
    ['id' => 'royal', 'name' => 'Royal', 'kofi' => 'abc123def1', 'version' => 2],
    ['id' => 'neon-arrival', 'name' => 'Neon Night', 'look' => 'neon-night'],
    ['id' => 'later-arrival', 'name' => 'Later', 'look' => 'later'],
    ['id' => 'warp', 'name' => 'Warp', 'from' => gmdate('Y-m-d', time() + 86400 * 3)],
    ['id' => 'kindred', 'name' => 'Kindred', 'earned' => true],
    ['id' => 'hello', 'name' => 'Pop in'],
    ['id' => '../up', 'name' => 'Escape'],
]]));
[$s, , $b] = call($url, 'GET', ['v' => '1']);
check('the list names the released entrances, a look\'s own with its look and Kindred as earned; never a later one, Pop in or a broken id',
    $s === 200 && ($b['entrances'] ?? null) === [['id' => 'royal', 'name' => 'Royal', 'kofi' => 'abc123def1', 'version' => 2],
        ['id' => 'neon-arrival', 'name' => 'Neon Night', 'kofi' => '', 'version' => 1, 'look' => 'neon-night'],
        ['id' => 'kindred', 'name' => 'Kindred', 'kofi' => '', 'version' => 1, 'earned' => true]], [$s, $b['entrances'] ?? null]);
[$s] = call($url, 'GET', ['v' => '1', 'entrance' => 'royal']);
check('no file for an entrance whose file is not there yet', $s === 404, $s);
$entrance_file = "PSEN\x01" . str_repeat("\x07", 64) . random_bytes(300);
foreach (['royal', 'warp', 'later-arrival', 'hello'] as $e) {
    file_put_contents($work . '/looks/' . $e . '.psrptentrance', $entrance_file);
}
[$s, , $b] = call($url, 'GET', ['v' => '1']);
$listed = array_column($b['entrances'] ?? [], null, 'id');
check('with its file, an entrance says how large it is', ($listed['royal']['size'] ?? 0) === strlen($entrance_file)
    && !isset($listed['neon-arrival']['size']), $listed);
[$s, $raw, , $type] = call($url, 'GET', ['v' => '1', 'entrance' => 'royal']);
check('a released entrance\'s file goes to anybody, as it is', $s === 200 && $raw === $entrance_file
    && strpos((string) $type, 'application/octet-stream') === 0, [$s, $type]);
[$s] = call($url, 'GET', ['v' => '1', 'entrance' => 'warp']);
[$s2] = call($url, 'GET', ['v' => '1', 'entrance' => 'later-arrival']);
[$s3] = call($url, 'GET', ['v' => '1', 'entrance' => 'hello']);
[$s4] = call($url, 'GET', ['v' => '1', 'entrance' => '../royal']);
check('never one before its day, a look\'s before its look, Pop in or another folder', $s === 404 && $s2 === 404 && $s3 === 404 && $s4 === 404,
    [$s, $s2, $s3, $s4]);
foreach (['royal', 'warp', 'later-arrival', 'hello'] as $e) {
    unlink($work . '/looks/' . $e . '.psrptentrance');
}
[$st, $out, $err] = $cli(['issue', 'kofi-entrance-0001', 'entrance:royal', 'plate:aurora']);
check('the operator issues a code for an entrance and a nameplate', $st === 0 && preg_match($code_re, $out, $m) === 1
    && strpos($out, 'entrance royal') !== false && strpos($out, 'nameplate aurora') !== false, [$st, $out, $err]);
$entrance_code = $m[0] ?? '';
$entrance_owner = $b64(random_bytes(32));
$entrance_inst = $b64(sodium_crypto_sign_publickey(sodium_crypto_sign_keypair()));
[$s, , $b] = call($url, 'POST', ['v' => '1', 'action' => 'redeem', 'code' => $entrance_code, 'owner' => $entrance_owner, 'inst' => $entrance_inst]);
$items = $proofs_of($b);
check('redeemed, it names its entrance and proves it, with the nameplate', $s === 200 && ($b['entrances'] ?? null) === ['royal']
    && isset($items['entrance:royal'], $items['plate:aurora']) && count($items) === 2, [$s, $b]);
check('the entrance\'s proof written exactly as coplay reads it, for this installation',
    preg_match('/^\{"v":1,"inst":"[A-Za-z0-9_-]{43}","item":"entrance:royal","iat":[0-9]+,"exp":[0-9]+\}$/', (string) ($items['entrance:royal']['payload'] ?? '')) === 1
    && ($items['entrance:royal']['inst'] ?? '') === $entrance_inst, $items);
[$s, , $b] = call($url, 'POST', ['v' => '1', 'action' => 'proof', 'owner' => $entrance_owner, 'inst' => $entrance_inst]);
check('and again whenever the app asks for its proofs', $s === 200 && isset($proofs_of($b)['entrance:royal']), [$s, $b]);
$supporter_owner = $b64(random_bytes(32));
$supporter_inst = $b64(sodium_crypto_sign_publickey(sodium_crypto_sign_keypair()));
[$s, , $b] = call($url, 'POST', ['v' => '1', 'action' => 'proof', 'owner' => $supporter_owner, 'inst' => $supporter_inst, 'key' => $supporter_key]);
check('a supporter gets no entrance\'s proof: the supporter\'s proof covers every one but Kindred', $s === 200
    && isset($proofs_of($b)['supporter:project']) && !array_filter(array_keys($proofs_of($b)), fn ($i) => strncmp($i, 'entrance:', 9) === 0), [$s, $b]);
unlink($work . '/looks/emotes.json');
unlink($work . '/looks/entrances.json');

// The levels of VacuumAdventure (TikNova): a signed list and a pack for each level, one folder for each version of the game;
// a code holds levels, all of them, or levels its buyer still chooses
$level_list = json_encode(['v' => 1, 'engine' => 1, 'levels' => [['id' => 'japan', 'name' => 'Japanese house', 'sha256' => str_repeat('a', 64), 'size' => 9],
    ['id' => 'moon', 'name' => 'On the moon', 'sha256' => str_repeat('b', 64), 'size' => 9], ['id' => '../secret', 'name' => 'Escape'], ['id' => 'all', 'name' => 'Everything']]]);
mkdir($work . '/looks/levels/1', 0700, true);
file_put_contents($work . '/looks/levels/1/levels.json', json_encode(['list' => $level_list, 'sig' => 'made-by-the-pack-key']));
file_put_contents($work . '/looks/levels/1/japan.zip', "PK\x03\x04japan");
file_put_contents($work . '/looks/levels/1/moon.zip', "PK\x03\x04moon");
file_put_contents($work . '/looks/levels/offers.json', json_encode(['offers' => [['kofi' => 'one1one1on', 'levels' => 1], ['kofi' => 'five5five5', 'levels' => 5], ['kofi' => 'fif15fif15', 'levels' => 15], ['kofi' => 'all0all0al', 'all' => true]]]));
[$s, , $b] = call($url, 'GET', ['v' => '1', 'levels' => '1']);
check('the list of levels goes to anybody as it was signed', $s === 200 && ($b['levels'] ?? null) === ['list' => $level_list, 'sig' => 'made-by-the-pack-key'], [$s, $b]);
foreach (['2', '../1', '01', '', '1/../1'] as $engine) {
    [$s] = call($url, 'GET', ['v' => '1', 'levels' => $engine]);
    check('no levels for a version there are none for: ' . $engine, $s === 404, $s);
}
[, , $b] = call($url, 'GET', ['v' => '1']);
check('ControlTogether\'s own list says nothing of them', !isset($b['levels']), array_keys($b ?? []));
[$offers] = $lib('[$d] = $in; return [psrpt_looks_level_offer($d, "ONE1one1on"), psrpt_looks_level_offer($d, "five5five5"), psrpt_looks_level_offer($d, "fif15fif15"), psrpt_looks_level_offer($d, "all0all0al"), psrpt_looks_level_offer($d, "70827d3b8c"), psrpt_looks_level_offer($d, "")];', [$work . '/looks']);
check('the shop\'s webhook learns what a Ko-fi item holds', $offers === [[[], 1], [[], 5], [[], 15], [['all'], 0], null, null], $offers);
[$a_day] = $lib('return PSRPT_LOOKS_CHOOSE_PER_DAY;');
check('two packages of fifteen are chosen on one day, unless the server says otherwise', $a_day >= 30, $a_day);
[$words] = $lib('return psrpt_looks_code_words(["levels" => ["all", "moon"], "level_credits" => 5], [], [], [], [], [], [], ["moon" => "On the moon"]);', []);
check('a new code\'s e-mail names its levels', $words === 'all levels of VacuumAdventure, the VacuumAdventure level On the moon, 5 VacuumAdventure levels to choose', $words);
// a lost membership's e-mail says where its levels are redeemed, but only once the server has levels
$told = '[$d, $c] = $in; @mkdir($c); $m = str_repeat("c", 64); psrpt_looks_code_create($c, [], "kofi-member-levels", str_repeat("d", 64), $m); $got = "";
    $n = psrpt_looks_lost($c, $d, $m, "member@buyer.example", function (...$a) use (&$got) { $got .= json_encode($a); return true; }, time()); return [$n, strpos($got, "TikNova") !== false];';
mkdir($work . '/looks-without-levels', 0700, true);
$named = [$lib($told, [$work . '/looks', $work . '/codes-a']), $lib($told, [$work . '/looks-without-levels', $work . '/codes-b'])];
check('a membership\'s new code names TikNova too, once there are levels', $named[0][0] === [1, true] && $named[1][0] === [1, false], $named);
// codes that hold levels alone go in the game's own e-mail, from its name; what else the address bought in ControlTogether's beside it
$lost_game = $lib('[$d, $c] = $in; $m = str_repeat("e", 64); $out = [];
    psrpt_looks_code_create($c, [], "kofi-game-1", "", $m, [], 0, [], [], [], ["all"]); psrpt_looks_code_create($c, [], "kofi-game-2", "", $m, [], 0, [], [], [], ["moon"], 4);
    $send = function (string $to, string $subject, string $text, string $html, string $as) use (&$out): bool { $out[] = [$subject, $text, $html, $as]; return true; };
    psrpt_looks_lost($c, $d, $m, "player@buyer.example", $send, time());
    psrpt_looks_code_create($c, ["neon-night"], "kofi-game-3", "", $m); psrpt_looks_lost($c, $d, $m, "player@buyer.example", $send, time());
    // One of the two does not go out: its codes stay as they were, the others are replaced
    $before = psrpt_looks_codes_of_mark($c, $m);
    $some = fn (string $to, string $subject, string $text, string $html, string $as): bool => $as === "VacuumAdventure";
    $out[] = psrpt_looks_lost($c, $d, $m, "player@buyer.example", $some, time());
    $after = psrpt_looks_codes_of_mark($c, $m);
    $out[] = [count($before), count($after), array_map(fn ($r) => $r["looks"] ?? [], array_values(array_intersect_key($after, $before)))];
    $out[] = psrpt_looks_lost($c, $d, str_repeat("f", 64), "nobody@buyer.example", $send, time());
    return $out;', [$work . '/looks', $work . '/codes-g'])[0];
[$subject, $text, $html, $as] = $lost_game[0] ?? ['', '', '', ''];
check('levels alone: new codes in an e-mail of VacuumAdventure\'s own, that says TikNova and nothing of ControlTogether', $as === 'VacuumAdventure' && $subject === 'Your new codes for VacuumAdventure'
    && count($codes_in($text)) === 2 && $codes_in($text) === $codes_in($html) && strpos($text, 'TikNova under 3D Games > VacuumAdventure > Levels') !== false
    && strpos($text, 'the VacuumAdventure level On the moon, 4 VacuumAdventure levels to choose') !== false && stripos($text . $html . $subject, 'ControlTogether') === false, $lost_game[0] ?? null);
check('and in the game\'s look: its picture and colours, none of the other\'s', strpos($html, 'https://vacuumadventure.com/media/share.jpg') !== false && strpos($html, '#ffcd5c') !== false
    && strpos($html, '#8c52ff') === false && strpos($html, '#a77bff') === false && strpos($html, '#e7e4fa') === false && strpos($html, '<script') === false, $html);
check('with a look beside them, the levels still go in the game\'s own e-mail', ($lost_game[1][3] ?? '') === 'VacuumAdventure' && count($codes_in($lost_game[1][1] ?? '')) === 2
    && stripos(implode(' ', $lost_game[1] ?? []), 'ControlTogether') === false, $lost_game[1] ?? null);
check('and the look in ControlTogether\'s, without a word of the game', ($lost_game[2][3] ?? '') === 'ControlTogether' && ($lost_game[2][0] ?? '') === 'Your new code for ControlTogether'
    && count($codes_in($lost_game[2][1] ?? '')) === 1 && stripos(($lost_game[2][1] ?? '') . ($lost_game[2][2] ?? ''), 'VacuumAdventure') === false && strpos($lost_game[2][2] ?? '', '#8c52ff') !== false, $lost_game[2] ?? null);
check('an e-mail that does not go out leaves its own codes as they were, and only those', array_slice($lost_game, 3) === [2, [3, 3, [['neon-night']]], 0], array_slice($lost_game, 3));
[$st, $out, $err] = $cli(['issue', 'kofi-level-0001', 'levels:1']);
check('a code for one level to choose', $st === 0 && preg_match($code_re, $out, $m) === 1 && strpos($out, 'for 1 level(s) to choose') !== false, [$st, $out, $err]);
$level_code = $m[0] ?? '';
[$st] = $cli(['issue', 'kofi-level-0002', 'level:nowhere']);
check('not for a level there is none of', $st === 1, $st);
$player = $b64(random_bytes(32));
$player_inst = $b64(sodium_crypto_sign_publickey(sodium_crypto_sign_keypair()));
$as_player = ['v' => '1', 'owner' => $player, 'inst' => $player_inst];
[$s, , $b] = call($url, 'POST', ['v' => '1', 'action' => 'peek', 'code' => $level_code]);
check('peek says what it holds, and takes no place', $s === 200 && ($b['levels'] ?? null) === [] && ($b['level_credits'] ?? null) === 1 && ($b['used'] ?? null) === 0, [$s, $b]);
[$s, , $b] = call($url, 'POST', $as_player + ['action' => 'choose_level', 'level' => 'japan']);
check('nothing to choose before a code was redeemed', $s === 403 && ($b['code'] ?? '') === 'none', [$s, $b]);
[$s, , $b] = call($url, 'POST', $as_player + ['action' => 'redeem', 'code' => $level_code]);
check('redeemed, it says so', $s === 200 && ($b['level_credits'] ?? null) === 1 && ($b['proofs'] ?? null) === [], [$s, $b]);
[$s] = call($url, 'POST', $as_player + ['action' => 'level', 'id' => 'japan', 'engine' => '1']);
check('no pack before a level was chosen', $s === 403, $s);
[$s] = call($url, 'POST', $as_player + ['action' => 'choose_level', 'level' => 'nowhere']);
[$s2] = call($url, 'POST', $as_player + ['action' => 'choose_level', 'level' => 'all']);
check('no level there is none of, and never all of them for one', $s === 404 && $s2 === 404, [$s, $s2]);
[$s, , $b] = call($url, 'POST', $as_player + ['action' => 'choose_level', 'level' => 'japan']);
$items = $proofs_of($b);
check('the level the buyer chooses is theirs, proven for this installation', $s === 200 && ($b['levels'] ?? null) === ['japan'] && ($b['level_credits'] ?? null) === 0
    && ($b['member'] ?? null) === false && array_keys($items) === ['level:japan'] && $items['level:japan']['inst'] === $player_inst, [$s, $b]);
[$s, , $b] = call($url, 'POST', $as_player + ['action' => 'choose_level', 'level' => 'japan']);
[$s2, , $b2] = call($url, 'POST', $as_player + ['action' => 'choose_level', 'level' => 'moon']);
check('never twice, and no more than were paid for', $s === 409 && ($b['code'] ?? '') === 'covered' && $s2 === 403 && ($b2['code'] ?? '') === 'none', [$b, $b2]);
[$s, $raw, , $type] = call($url, 'POST', $as_player + ['action' => 'level', 'id' => 'japan', 'engine' => '1']);
check('its pack comes as it is', $s === 200 && $raw === "PK\x03\x04japan" && $type === 'application/octet-stream', [$s, $type]);
[$s] = call($url, 'POST', $as_player + ['action' => 'level', 'id' => 'moon', 'engine' => '1']);
[$s2] = call($url, 'POST', $as_player + ['action' => 'level', 'id' => 'levels', 'engine' => '1']);
[$s3] = call($url, 'POST', $as_player + ['action' => 'level', 'id' => 'japan', 'engine' => '../1']);
check('no other level\'s, and no other file', $s === 403 && $s2 === 404 && $s3 === 404, [$s, $s2, $s3]);
[$s] = call($url, 'POST', ['v' => '1', 'action' => 'level', 'id' => 'moon', 'engine' => '1', 'key' => $supporter_key]);
[$s2] = call($url, 'POST', ['v' => '1', 'action' => 'level', 'id' => 'moon', 'engine' => '1', 'key' => $key('c1c1c1c1c1c1c1c1', time() - 60)]);
[$s3] = call($url, 'POST', ['v' => '1', 'action' => 'level', 'id' => 'moon', 'engine' => '1']);
check('every level for a supporter, none for a key that ran out or for nobody', $s === 200 && $s2 === 403 && $s3 === 403, [$s, $s2, $s3]);
$other = ['v' => '1', 'owner' => $b64(random_bytes(32)), 'inst' => $b64(sodium_crypto_sign_publickey(sodium_crypto_sign_keypair()))];
[$s, , $b] = call($url, 'POST', $other + ['action' => 'redeem', 'code' => $level_code]);
check('the buyer\'s second computer has the chosen level too', $s === 200 && ($b['levels'] ?? null) === ['japan'] && ($b['level_credits'] ?? null) === 0 && isset($proofs_of($b)['level:japan']), [$s, $b]);
[$st, $out] = $cli(['issue', 'kofi-level-0003', 'level:all']);
preg_match($code_re, $out, $m);
call($url, 'POST', $as_player + ['action' => 'redeem', 'code' => $m[0] ?? '']);
[$s, , $b] = call($url, 'POST', $as_player + ['action' => 'levels']);
check('all codes of an installation together, all levels among them', $s === 200 && ($b['levels'] ?? null) === ['japan', 'all'] && isset($proofs_of($b)['level:all'], $proofs_of($b)['level:japan']), [$s, $b]);
[$s] = call($url, 'POST', $as_player + ['action' => 'level', 'id' => 'moon', 'engine' => '1']);
[$s2, , $b] = call($url, 'POST', $as_player + ['action' => 'choose_level', 'level' => 'moon']);
check('then every pack comes, and there is nothing left to choose', $s === 200 && $s2 === 409, [$s, $s2, $b]);
[$s] = call($url, 'POST', $as_player + ['action' => 'release']);
[$s2] = call($url, 'POST', $as_player + ['action' => 'level', 'id' => 'moon', 'engine' => '1']);
check('a computer that gave its places back gets nothing more', $s === 200 && $s2 === 403, [$s, $s2]);

// The operator's numbers of the game: day sums that say nothing of who, and in a code's record where it came from and
// which of its levels were chosen
$counted = $lib('[$d] = $in; return psrpt_looks_level_counts($d)[gmdate("Y-m-d")] ?? null;', [$work . '/looks'])[0];
check('the day\'s sums: the list, each installation once, no member, each pack by whom it was for', $counted === ['list' => 1, 'installs' => 1, 'members' => 0,
    'bought' => ['moon' => 1, 'japan' => 1], 'member' => ['moon' => 1]], $counted);
$kept = implode('', array_map('file_get_contents', glob($work . '/looks/counts/levels/*') ?: []));
check('nothing in them names an installation or a key', $kept !== '' && preg_match('/[0-9a-f]{12}|psrpt/', $kept) === 0, $kept);
$level_record = $lib('return json_decode((string) file_get_contents(psrpt_looks_code_file($codes, $in[0])), true);', [$level_code])[0];
check('a code says that it was made by hand and which level was chosen', ($level_record['from'] ?? '') === 'hand' && ($level_record['chosen'] ?? null) === ['japan']
    && ($level_record['level_credits'] ?? null) === 0, $level_record);
[$froms] = $lib('$from = fn ($f) => json_decode((string) file_get_contents(psrpt_looks_code_file($codes, psrpt_looks_code_create($codes, [], "kofi-from-$f", "", "", [], 0, [], [], [], [], 1, $f))), true)["from"] ?? null;
    return [$from("kofi"), $from("else")];');
check('one of the shop\'s says that, and nothing else is kept', $froms === ['kofi', null], $froms);
[$old_counts] = $lib('[$d] = $in; mkdir("$d/counts/levels", 0700, true); $now = gmmktime(12, 0, 0, 6, 15, 2026); file_put_contents("$d/counts/levels/2024-05.json", "{}"); file_put_contents("$d/counts/levels/2024-06.json", "{\"2024-06-20\":{\"list\":2,\"bought\":{\"../x\":1,\"moon\":3}}}");
    psrpt_looks_level_count($d, "list", $now); file_put_contents("$d/counts/levels/2026-05.json", "broken"); return [array_map("basename", glob("$d/counts/levels/*")), psrpt_looks_level_counts($d)];', [$work . '/counts-alone']);
check('they are kept for two years; a broken file or a strange id counts for nothing', $old_counts[0] === ['2024-06.json', '2026-05.json', '2026-06.json']
    && $old_counts[1] === ['2024-06-20' => ['list' => 2, 'installs' => 0, 'members' => 0, 'bought' => ['moon' => 3], 'member' => []],
        '2026-06-15' => ['list' => 1, 'installs' => 0, 'members' => 0, 'bought' => [], 'member' => []]], $old_counts);

// Whoever has every level fetches every one on one day, however many there are; one and the same only so often
$many = array_map(fn ($n) => 'many-' . $n, range(1, 205));
foreach ($many as $id) {
    file_put_contents($work . '/looks/levels/1/' . $id . '.zip', "PK\x03\x04" . $id);
}
[, $out] = $cli(['issue', 'kofi-level-0004', 'level:all']);
preg_match($code_re, $out, $m);
$as_fan = ['v' => '1', 'owner' => $b64(random_bytes(32))];
call($url, 'POST', $as_fan + ['action' => 'redeem', 'code' => $m[0] ?? '']);
foreach (['with a code for all' => $as_fan, 'with a supporter key' => ['v' => '1', 'key' => $supporter_key]] as $how => $who) {
    $came = array_filter($many, fn ($id) => call($url, 'POST', $who + ['action' => 'level', 'id' => $id, 'engine' => '1'])[0] === 200);
    check('all 205 levels come on one day ' . $how, count($came) === 205, count($came));
    $again = array_map(fn () => call($url, 'POST', $who + ['action' => 'level', 'id' => 'many-7', 'engine' => '1'])[0], range(2, 13));
    check('one and the same twelve times, and then no more ' . $how, $again === array_merge(array_fill(0, 11, 200), [429]), $again);
    [$s] = call($url, 'POST', $who + ['action' => 'level', 'id' => 'many-8', 'engine' => '1']);
    check('while the others still come ' . $how, $s === 200, $s);
}
array_map('unlink', glob($work . '/looks/levels/1/many-*.zip'));

$inviter = $b64(random_bytes(32));
$inviter_pair = sodium_crypto_sign_keypair();
$inviter_inst = $b64(sodium_crypto_sign_publickey($inviter_pair));
call($url, 'POST', ['v' => '1', 'action' => 'proof', 'owner' => $inviter, 'inst' => $inviter_inst]);
[$s, , $b] = call($url, 'POST', ['v' => '1', 'action' => 'invite', 'owner' => $inviter]);
$r = (string) ($b['r'] ?? '');
check('one\'s invite code, nobody vouched yet', $s === 200 && preg_match('/^[2-9a-hjkmnp-z]{10}$/', $r) === 1 && ($b['friends'] ?? -1) === 0
    && ($b['rewarded'] ?? null) === false, [$s, $b]);
[, , $b] = call($url, 'POST', ['v' => '1', 'action' => 'invite', 'owner' => $inviter]);
check('the same code every time', ($b['r'] ?? '') === $r, $b);
$friend = function (string $network, ?string $code = null, ?string $secret_key = null) use ($url, $b64, &$r): array {
    $pair = sodium_crypto_sign_keypair();
    $inst = $b64(sodium_crypto_sign_publickey($pair));
    $code = $code ?? $r;
    $sig = $b64(sodium_crypto_sign_detached('psrpt-vouch1 ' . $code, $secret_key ?? sodium_crypto_sign_secretkey($pair)));
    return [$inst, $sig, call($url, 'POST', ['v' => '1', 'action' => 'vouch', 'r' => $code, 'inst' => $inst, 'sig' => $sig], ['X-Test-Client: ' . $network])];
};
[, , [$s, , $b]] = $friend('203.0.113.7', null, sodium_crypto_sign_secretkey(sodium_crypto_sign_keypair()));
check('a vouch signed by another key counts for nothing', $s === 400, [$s, $b]);
[, , [$s, , $b]] = $friend('203.0.113.7', 'zzzzzzzzzz');
check('nor one for an invite there is none of', $s === 404 && ($b['code'] ?? '') === 'unknown', [$s, $b]);
$own_sig = $b64(sodium_crypto_sign_detached('psrpt-vouch1 ' . $r, sodium_crypto_sign_secretkey($inviter_pair)));
[$s, , $b] = call($url, 'POST', ['v' => '1', 'action' => 'vouch', 'r' => $r, 'inst' => $inviter_inst, 'sig' => $own_sig], ['X-Test-Client: 203.0.113.7']);
check('the inviter\'s own installation never vouches', $s === 403 && ($b['code'] ?? '') === 'own', [$s, $b]);
[$first_inst, $first_sig, [$s, , $b]] = $friend('203.0.113.7');
check('a new friend vouches', $s === 200 && ($b['ok'] ?? null) === true && ($b['done'] ?? null) === false, [$s, $b]);
[$s, , $b] = call($url, 'POST', ['v' => '1', 'action' => 'vouch', 'r' => $r, 'inst' => $first_inst, 'sig' => $first_sig], ['X-Test-Client: 198.51.100.9']);
check('an installation vouches once in its life', $s === 409 && ($b['code'] ?? '') === 'already', [$s, $b]);
[, , [$s, , $b]] = $friend('203.0.113.80');
[, , [$s2, , $b2]] = $friend('203.0.113.99');
check('three from one network on one day: not yet', $s === 200 && $s2 === 200 && ($b2['done'] ?? null) === false, [$s, $b, $s2, $b2]);
[, , $b] = call($url, 'POST', ['v' => '1', 'action' => 'invite', 'owner' => $inviter]);
check('three have vouched, not rewarded yet', ($b['friends'] ?? 0) === 3 && ($b['rewarded'] ?? null) === false && !isset($b['code']), $b);
$invite_file = $work . '/looks/codes/invites/o-' . hash('sha256', $inviter) . '.json';
$kept = json_decode((string) file_get_contents($invite_file), true);
check('of the friends only a network\'s keyed hash and a day are kept', is_array($kept) && count($kept['vouches'] ?? []) === 3
    && strpos((string) json_encode($kept), '203.0.113') === false && strpos((string) json_encode($kept), $first_inst) === false, $kept);
// The first came yesterday (the file as a day later would have it)
$kept['vouches'][0]['d'] = gmdate('Y-m-d', time() - 86400);
file_put_contents($invite_file, json_encode($kept));
[, , [$s, , $b]] = $friend('198.51.100.20');
check('a fourth from another network, on another day than the first: the set', $s === 200 && ($b['done'] ?? null) === true, [$s, $b]);
[, , $b] = call($url, 'POST', ['v' => '1', 'action' => 'invite', 'owner' => $inviter]);
$kindred = (string) ($b['code'] ?? '');
check('the inviter learns it with its code', ($b['rewarded'] ?? null) === true && preg_match($code_re, $kindred) === 1, $b);
$kept = json_decode((string) file_get_contents($invite_file), true);
check('and of the friends nothing stays but how many they were', is_array($kept) && !isset($kept['vouches']) && ($kept['friends'] ?? 0) === 4, $kept);
$record = json_decode((string) file_get_contents($work . '/looks/codes/' . hash('sha256', $kindred) . '.json'), true);
check('the Kindred set, of every kind one, the inviter\'s already', is_array($record) && ($record['skins'] ?? []) === ['kindred']
    && ($record['plates'] ?? []) === ['kindred'] && ($record['emotes'] ?? []) === ['kindred'] && ($record['entrances'] ?? []) === ['kindred']
    && ($record['looks'] ?? []) === ['kindred'] && ($record['owners'] ?? []) === [hash('sha256', $inviter)], $record);
[$s, , $b] = call($url, 'POST', ['v' => '1', 'action' => 'proof', 'owner' => $inviter, 'inst' => $inviter_inst]);
check('its nameplate\'s and its entrance\'s proofs come with the others', $s === 200 && isset($proofs_of($b)['plate:kindred'], $proofs_of($b)['entrance:kindred']), [$s, $b]);
[, , [$s, , $b]] = $friend('192.0.2.5');
check('later friends change nothing', $s === 200 && ($b['done'] ?? null) === true, [$s, $b]);
// The Kindred look is earned: listed as such with no Ko-fi item, never a supporter key's, the inviter's by the set's code
$looks_before = (string) file_get_contents($work . '/looks/looks.json');
$listed = json_decode($looks_before, true);
$listed['looks'][] = ['id' => 'kindred', 'name' => 'Kindred', 'version' => 1, 'from' => '2020-01-01', 'earned' => true, 'kofi' => 'shouldvanish'];
file_put_contents($work . '/looks/looks.json', json_encode($listed));
file_put_contents($work . '/looks/kindred.psrptpack', json_encode(['psrptpack' => 1, 'id' => 'kindred', 'name' => 'Kindred', 'files' => []]));
[$s, , $b] = call($url, 'GET', ['v' => '1']);
$kindred_line = array_values(array_filter($b['looks'] ?? [], fn ($l) => ($l['id'] ?? '') === 'kindred'))[0] ?? [];
check('an earned look is listed as earned, with no Ko-fi item', ($kindred_line['earned'] ?? null) === true && !isset($kindred_line['kofi']), $kindred_line);
[$s, , $b] = call($url, 'POST', ['v' => '1', 'action' => 'get', 'id' => 'kindred', 'key' => $ann]);
check('a supporter key does not get it', $s === 403 && ($b['code'] ?? '') === 'earned', [$s, $b]);
[$s, $raw] = call($url, 'POST', ['v' => '1', 'action' => 'get', 'id' => 'kindred', 'owner' => $inviter]);
check('the one who brought their friends does, by the set\'s code', $s === 200 && strpos($raw, '"id":"kindred"') !== false, [$s, substr($raw, 0, 80)]);
// A vouch's network is forgotten 30 days after it: its hash goes, and it keeps counting as a network of its own
[$forgot] = $lib('$now = gmmktime(12, 0, 0, 3, 1, 2027);
    return [psrpt_looks_vouches_forget([["n" => "aa", "d" => "2027-01-10"], ["n" => "aa", "d" => "2027-01-11"], ["n" => "bb", "d" => "2027-01-12"],
        ["n" => "bb", "d" => "2027-02-25"], ["n" => "cc", "d" => "2027-02-26"]], $now),
        psrpt_looks_vouch_networks(psrpt_looks_vouches_forget([["n" => "aa", "d" => "2027-01-10"], ["n" => "aa", "d" => "2027-01-11"],
        ["n" => "bb", "d" => "2027-01-12"], ["n" => "bb", "d" => "2027-02-25"], ["n" => "cc", "d" => "2027-02-26"]], $now))];');
check('old vouches lose their network and keep their day; one per forgotten network still counts', ($forgot[0] ?? null) === [
    ['n' => '', 'd' => '2027-01-10', 'x' => 1], ['n' => '', 'd' => '2027-01-11'], ['n' => '', 'd' => '2027-01-12'],
    ['n' => 'bb', 'd' => '2027-02-25'], ['n' => 'cc', 'd' => '2027-02-26']], $forgot);
check('so the networks still number three (aa forgotten, bb and cc known)', ($forgot[1] ?? null) === 3, $forgot);
@mkdir($work . '/looks/codes/invites', 0700, true);
file_put_contents($work . '/looks/codes/invites/o-' . str_repeat('ab', 32) . '.json', json_encode(['r' => 'zzzzzzzzzz', 'made' => 1,
    'vouches' => [['n' => str_repeat('f', 64), 'd' => '2020-01-01']]]));
file_put_contents($work . '/looks/codes/invites/o-' . str_repeat('cd', 32) . '.json', json_encode(['r' => 'yyyyyyyyyy', 'made' => 1, 'friends' => 3,
    'code' => 'X', 'rewarded' => 1]));
@unlink($work . '/looks/codes/invites/swept');
[$swept] = $lib('psrpt_looks_invites_sweep($codes, time()); return [json_decode((string) file_get_contents($codes . "/invites/o-' . str_repeat('ab', 32) . '.json"), true),
    (string) file_get_contents($codes . "/invites/swept")];');
check('the daily sweep forgets old networks of invites nobody vouched for again', ($swept[0]['vouches'] ?? null) === [['n' => '', 'd' => '2020-01-01', 'x' => 1]]
    && ($swept[1] ?? '') === gmdate('Y-m-d'), $swept);
check('and leaves a rewarded one as it is', (string) file_get_contents($work . '/looks/codes/invites/o-' . str_repeat('cd', 32) . '.json')
    === json_encode(['r' => 'yyyyyyyyyy', 'made' => 1, 'friends' => 3, 'code' => 'X', 'rewarded' => 1]));
unlink($work . '/looks/codes/invites/o-' . str_repeat('ab', 32) . '.json');
unlink($work . '/looks/codes/invites/o-' . str_repeat('cd', 32) . '.json');

file_put_contents($work . '/looks/looks.json', $looks_before);
unlink($work . '/looks/kindred.psrptpack');
unlink($work . '/proof.key');

check('the folder is never served', is_file($work . '/looks/.htaccess'));
$text = (string) @file_get_contents($log);
check('no warning, notice or error', preg_match('/(Warning|Notice|Deprecated|Fatal error|Parse error)/', $text) === 0, $text);
check('no key in the folder', strpos(implode('', array_map('file_get_contents', array_filter(array_merge(glob($work . '/looks/*') ?: [], glob($work . '/looks/counts/*/*') ?: []), 'is_file'))), 'psrpt-s1.') === false);

// ---- A membership bought as a thing of its own, to give away (psrpt_looks_member_gift()): not the buyer's, its days
// begin when it is redeemed, after the ones its installation has already
$pool_before = (string) file_get_contents($work . '/looks/codes/pool.txt');
$gift_ids = array_map(fn () => bin2hex(random_bytes(8)), range(1, 7));
file_put_contents($work . '/looks/codes/pool.txt', $pool_before . $pool_text($gift_ids, 16));
$gift = fn (string $order, string $tier, int $want, int $days, int $at = 0) => $lib('return psrpt_looks_member_gift($codes, $in[0], $in[1], $in[2], $in[3], $in[4] ?: time());',
    [hash('sha256', "a keyed hash of order $order"), $tier, $want, $days, $at])[0];
$gift_code = fn (string $order) => $lib('return psrpt_looks_code_create($codes, [], "kofi-gift-" . $in[1], $in[0]);', [hash('sha256', "a keyed hash of order $order"), $order])[0];
$gift_record = fn (string $order) => $lib('return psrpt_looks_member_read($codes, $in[0]);', [hash('sha256', "a keyed hash of order $order")])[0];
$look_at = fn (string $c) => call($url, 'POST', ['v' => '1', 'action' => 'peek', 'code' => $c]);
$gives = $b64(random_bytes(32));
$given_to = $b64(random_bytes(32));
$near = fn ($a, int $b) => is_int($a) && abs($a - $b) < 120;

// The giver is a supporter themselves, and buys three months of Streamer for a friend
$gives_own = $lib('return psrpt_looks_member_pay($codes, $in[0], "", "Supporter", 1, 31, time());', [hash('sha256', "a keyed hash of the giver's address")])[0];
$gives_code = $lib('return psrpt_looks_code_create($codes, [], "kofi-giver", $in[0]);', [hash('sha256', "a keyed hash of the giver's address")])[0];
[, , $b0] = $redeem($gives_code, $gives);
$ago = time() - 20 * 86400;
$made = $gift('A', 'Streamer', 1, 93, $ago);
$again = $gift('A', 'Streamer', 1, 93);
$code_a = $gift_code('A');
check('a membership to give away waits: no time runs, no id of the pool is taken, the shop\'s message again changes nothing',
    ($made['wait'] ?? 0) === 93 && ($made['until'] ?? -1) === 0 && ($made['places'] ?? null) === [] && ($again['created'] ?? 0) === $ago, [$made, $again]);
check('the giver\'s own membership is as it was', $near($lib('return psrpt_looks_member_read($codes, $in[0]);', [hash('sha256', "a keyed hash of the giver's address")])[0]['until'] ?? 0,
    (int) ($gives_own['record']['until'] ?? 0)));
[$s, , $b] = $look_at((string) $code_a);
check('its code says what it is: the tier, the days, that they wait, and that nobody used it', $s === 200 && ($b['member'] ?? '') === 'Streamer'
    && ($b['member_days'] ?? 0) === 93 && ($b['member_waits'] ?? false) === true && ($b['used'] ?? -1) === 0, $b);
[$s, , $b] = $redeem((string) $code_a, $given_to);
check('its days begin when the friend redeems it, not when it was bought', $s === 200 && ($b['member'] ?? '') === 'active' && $near($b['until'] ?? 0, time() + 93 * 86400), [$s, $b]);
$until_a = (int) ($b['until'] ?? 0);

// ---- One of a batch: many codes an operator makes at once to be handed out, with a last day for redeeming
$batch_id = bin2hex(random_bytes(16));
$batch_code = fn (int $no, string $by, string $member = '') => $lib('return psrpt_looks_code_create($codes, $in[0] === "" ? ["neon-night"] : [], "batch-" . $in[1], $in[0], "", [], 0, [], [], [], [], 0, "hand",
    ["id" => $in[2], "no" => $in[1], "redeem_by" => $in[3]]);', [$member, $no, $batch_id, $by])[0];
$batch_record = fn (string $c) => json_decode((string) file_get_contents($work . '/looks/codes/' . hash('sha256', $c) . '.json'), true);
$day_in = fn (int $days): string => gmdate('Y-m-d', time() + $days * 86400);
$in_time = $batch_code(7, $day_in(3));
check('a code of a batch knows its batch, its number and its last day', array_intersect_key($batch_record($in_time), ['batch' => 0, 'no' => 0, 'redeem_by' => 0, 'redeemed' => 0])
    === ['batch' => $batch_id, 'no' => 7, 'redeem_by' => $day_in(3)], $batch_record($in_time));
$batch_owner = $b64(random_bytes(32));
[$s, , $b] = $redeem($in_time, $batch_owner);
$batch_first = $batch_record($in_time)['redeemed'] ?? 0;
check('redeemed in time it works as any code, and it is noted when', $s === 200 && ($b['looks'] ?? []) === ['neon-night'] && $near($batch_first, time()), [$s, $b]);
$kept_batch = $batch_record($in_time);
$kept_batch['redeem_by'] = $day_in(-5);
$kept_batch['redeemed'] = $batch_first - 6 * 86400;
file_put_contents($work . '/looks/codes/' . hash('sha256', $in_time) . '.json', json_encode($kept_batch));
[$s, , $b] = $redeem($in_time, $b64(random_bytes(32)));
check('another computer of theirs comes in after the last day, and the first time stays', $s === 200 && ($batch_record($in_time)['redeemed'] ?? 0) === $batch_first - 6 * 86400, [$s, $b]);
$call_release = call($url, 'POST', ['v' => '1', 'action' => 'release', 'owner' => $batch_owner]);
[$s] = $redeem($in_time, $b64(random_bytes(32)));
check('nor does it end for them once a computer gave up its place', $s === 200, $s);
$too_late = $batch_code(8, $day_in(-2));
$late_was = $batch_record($too_late);
[$s, , $b] = $redeem($too_late, $b64(random_bytes(32)));
[$s2, , $b2] = $look_at($too_late);
check('a code nobody redeemed by its last day is refused and says the day, looked at and redeemed', [$s, $s2, $b['code'] ?? '', $b2['code'] ?? ''] === [410, 410, 'late', 'late']
    && strpos((string) ($b['error'] ?? ''), $day_in(-2)) !== false && $batch_record($too_late) === $late_was, [$s, $b, $s2, $b2]);
$late_said = $lib('$r = ["batch" => $in[0], "no" => 1, "redeem_by" => "2027-01-31"]; $at = fn ($t) => psrpt_looks_code_late($r, strtotime($t)) !== null;
    return [$at("2027-01-31 23:59:59 UTC"), $at("2027-02-01 11:59:59 UTC"), $at("2027-02-01 12:00:00 UTC"), psrpt_looks_code_late(["redeem_by" => "2027-01-31"], strtotime("2028-01-01")),
        psrpt_looks_code_late(["batch" => $in[0], "redeem_by" => "soon"], strtotime("2028-01-01")), psrpt_looks_code_late(["batch" => $in[0]], strtotime("2028-01-01"))];', [$batch_id])[0];
check('the day ends when it is over everywhere, and only a batch\'s code with a day has an end', $late_said === [false, false, true, null, null, null], $late_said);
$plain_code = $lib('return psrpt_looks_code_create($codes, ["neon-night"], "no-batch");', [])[0];
$redeem($plain_code, $b64(random_bytes(32)));
check('a code of no batch keeps nothing of this', !array_intersect_key($batch_record($plain_code), ['batch' => 0, 'no' => 0, 'redeem_by' => 0, 'redeemed' => 0]), $batch_record($plain_code));
// A month of Supporter each, handed out over weeks: the month of each begins with its own redeeming
$gift('batch-m', 'Supporter', 1, 31, $ago);
$month_code = $batch_code(9, '', hash('sha256', 'a keyed hash of order batch-m'));
[$s, , $b] = $redeem($month_code, $b64(random_bytes(32)));
check('a membership of a batch runs from its redeeming on', $s === 200 && ($b['member'] ?? '') === 'active' && $near($b['until'] ?? 0, time() + 31 * 86400) && $near($batch_record($month_code)['redeemed'] ?? 0, time()), [$s, $b]);

[$s, , $b] = $redeem((string) $code_a, $b64(random_bytes(32)));
[$s2, , $b2] = $renew($given_to);
check('a second computer and a renewal do not begin them anew', ($b['until'] ?? 0) === $until_a && ($b2['until'] ?? 0) === $until_a, [$b, $b2]);
[, , $b] = $look_at((string) $code_a);
check('once redeemed its code says so', !isset($b['member_waits']) && ($b['used'] ?? 0) === 2 && ($b['member_days'] ?? 0) === 93, $b);

// The same membership in TikNova: it opens every level of VacuumAdventure while it runs, by its supporter key
$gift('T', 'Supporter', 1, 31);
$code_t = (string) $gift_code('T');
$tik = ['v' => '1', 'owner' => $b64(random_bytes(32)), 'inst' => $b64(sodium_crypto_sign_publickey(sodium_crypto_sign_keypair()))];
[, , $b] = $look_at($code_t);
check('TikNova sees by peek that the code is a membership', ($b['member'] ?? '') === 'Supporter' && ($b['member_waits'] ?? false) === true, $b);
[, , $b] = call($url, 'POST', $tik + ['action' => 'redeem', 'code' => $code_t]);
[, , $b2] = call($url, 'POST', $tik + ['action' => 'levels']);
check('redeemed there it is active, with a key; no level is bought by it', ($b['member'] ?? '') === 'active' && isset($b['key']) && $near($b['until'] ?? 0, time() + 31 * 86400)
    && ($b2['member'] ?? null) === true && ($b2['levels'] ?? null) === [] && ($b2['level_credits'] ?? null) === 0, [$b, $b2]);
foreach (['japan', 'moon'] as $level) {
    [$s, $raw] = call($url, 'POST', ['v' => '1', 'action' => 'level', 'id' => $level, 'engine' => '1', 'key' => (string) ($b['key'] ?? '')]);
    check("its key gets the pack of $level", $s === 200 && $raw === "PK\x03\x04$level", $s);
}
[$s] = call($url, 'POST', $tik + ['action' => 'level', 'id' => 'moon', 'engine' => '1']);
check('its token alone gets none: nothing was bought', $s === 403, $s);
$member_days = $lib('[$d] = $in; return psrpt_looks_level_counts($d)[gmdate("Y-m-d")];', [$work . '/looks'])[0];
check('an installation with a membership that runs is counted as one', ($member_days['installs'] ?? 0) === 2 && ($member_days['members'] ?? 0) === 1, $member_days);
$lib('return psrpt_looks_member_revoke($codes, $in[0], time());', [hash('sha256', 'a keyed hash of order T')]);
[, , $b] = call($url, 'POST', $tik + ['action' => 'redeem', 'code' => $code_t]);
check('ended, it says so and gives no key', ($b['member'] ?? '') === 'ended' && !isset($b['key']), $b);

// The friend has one already: the next begins after it. The giver redeems one for themselves: after their own month
$gift('B', 'Supporter', 1, 186);
[$s, , $b] = $redeem((string) $gift_code('B'), $given_to);
check('a friend who has a membership gets the days after it', $s === 200 && $near($b['until'] ?? 0, $until_a + 186 * 86400), [$s, $b]);
[, , $b2] = $renew($given_to);
check('and renews the one that lasts longest', ($b2['until'] ?? 0) === ($b['until'] ?? 1), [$b, $b2]);
$gift('C', 'Supporter', 1, 365);
[, , $b] = $redeem((string) $gift_code('C'), $gives);
check('a year a supporter bought and redeems themselves adds to their own', $near($b['until'] ?? 0, (int) ($gives_own['record']['until'] ?? 0) + 365 * 86400), [$b0, $b]);

// A venue's: a key for each of four consoles, all from the same day. Then the pool is empty: nothing begins, nothing is lost
$gift('D', 'Venue', 4, 31);
$code_d = (string) $gift_code('D');
$consoles = array_map(fn () => $b64(random_bytes(32)), range(1, 5));
[$s, , $b] = $redeem($code_d, $consoles[0]);
check('without enough ids of the pool it waits, and no day runs', $s === 200 && ($b['member'] ?? '') === 'waiting' && ($gift_record('D')['wait'] ?? 0) === 31
    && ($gift_record('D')['until'] ?? -1) === 0, [$b, $gift_record('D')]);
file_put_contents($work . '/looks/codes/pool.txt', $pool_before . $pool_text(array_merge($gift_ids, array_map(fn () => bin2hex(random_bytes(8)), range(1, 4))), 16));
[, , $b] = $renew($consoles[0]);
$venue_keys = [$b['key'] ?? ''];
foreach ([1, 2, 3] as $n) {
    [, , $bn] = $redeem($code_d, $consoles[$n]);
    $venue_keys[] = $bn['key'] ?? '';
}
check('with the pool filled it begins: four consoles, four keys, 31 days from now', ($b['member'] ?? '') === 'active' && $near($b['until'] ?? 0, time() + 31 * 86400)
    && count(array_unique(array_filter($venue_keys))) === 4, [$b, $venue_keys]);
[$s] = $redeem($code_d, $consoles[4]);
check('a fifth console gets none', $s === 403, $s);

// Nobody redeems it: kept for four years, then forgotten
$gift('E', 'Supporter', 1, 31, time() - 3 * 365 * 86400);
$gift('F', 'Supporter', 1, 31, time() - 4 * 365 * 86400 - 60);
$lib('return psrpt_looks_members_sweep($codes, time());');
check('one that waits is kept for four years', $gift_record('E') !== null && $gift_record('F') === null, [$gift_record('E'), $gift_record('F')]);
check('the operator reads that it waits', strpos($lib('return psrpt_looks_member_text("x", psrpt_looks_member_read($codes, $in[0]));',
    [hash('sha256', 'a keyed hash of order E')])[0] ?? '', '31 days that begin with its first redeeming') !== false);

// The operator gives one more days before it is redeemed, and ends another (a refund): nothing begins, nothing is lost
file_put_contents($work . '/looks/codes/pool.txt', $pool_before . $pool_text(array_map(fn () => bin2hex(random_bytes(8)), range(1, 4)), 16));
$gift('G', 'Supporter', 1, 31);
$more = $lib('return psrpt_looks_member_pay($codes, $in[0], "", "Streamer", 1, 31, time());', [hash('sha256', 'a keyed hash of order G')])[0];
check('more days for one not redeemed yet wait with the others', ($more['record']['wait'] ?? 0) === 62 && ($more['record']['until'] ?? -1) === 0
    && ($more['record']['tier'] ?? '') === 'Streamer' && ($more['record']['places'] ?? null) === [], $more);
[$s, , $b] = $redeem((string) $gift_code('G'), $b64(random_bytes(32)));
check('and all of them begin when it is redeemed', $s === 200 && ($b['member'] ?? '') === 'active' && $near($b['until'] ?? 0, time() + 62 * 86400), [$s, $b]);
$gift('H', 'Supporter', 1, 31);
$code_h = (string) $gift_code('H');
$ended = $lib('return psrpt_looks_member_revoke($codes, $in[0], time());', [hash('sha256', 'a keyed hash of order H')])[0];
[, , $b] = $redeem($code_h, $b64(random_bytes(32)));
check('one the operator ended before anybody redeemed it gives no key', $ended === [] && !isset($b['key']) && ($gift_record('H')['wait'] ?? -1) === 0
    && ($gift_record('H')['places'] ?? null) === [], [$ended, $b, $gift_record('H')]);

// What the shop offers of them: memberships.json, only what is whole
file_put_contents($work . '/looks/memberships.json', json_encode(['memberships' => [
    ['tier' => 'streamer', 'kofi' => 'abc123', 'lengths' => [['months' => 3, 'price' => '27 €'], ['months' => 1, 'price' => '9 €'], ['months' => 0, 'price' => '1 €'], ['months' => 6]]],
    ['tier' => 'venue', 'kofi' => '', 'lengths' => [['months' => 1, 'price' => '29 €']]],
    ['tier' => 'owner', 'kofi' => 'abc124', 'lengths' => [['months' => 1, 'price' => '1 €']]],
    ['tier' => 'supporter', 'kofi' => 'abc125', 'lengths' => []],
]]));
[$s, , $b] = call($url . '?v=1', 'GET');
check('the list offers the tiers that have an item and a length, the shortest first', $s === 200 && ($b['memberships'] ?? null) === [['tier' => 'streamer', 'kofi' => 'abc123',
    'lengths' => [['months' => 1, 'price' => '9 €'], ['months' => 3, 'price' => '27 €']]]], $b['memberships'] ?? null);
unlink($work . '/looks/memberships.json');
[, , $b] = call($url . '?v=1', 'GET');
check('without the file nothing of them', !isset($b['memberships']), array_keys($b ?? []));
file_put_contents($work . '/looks/codes/pool.txt', $pool_before);

proc_terminate($process);
proc_close($process);

// The apps' own nameplates that are older than their look's set (Ember's, Sweetheart's) have no "look" in
// plates.json: listed as their look's once it is out, so that the apps' shop sells them with it (the same one a
// full set's code holds); before its day as ever, for whoever wears one. No other changes: one without a look, one
// whose look has a nameplate of its own, Kindred's
$aged = $work . '/ownplates';
@mkdir($aged);
$plate = ['ring' => ['#ffffff', '#000000'], 'text' => ['#ffffff', '#cccccc'], 'glow' => '#ffffff'];
file_put_contents($aged . '/plates.json', json_encode(['plates' => [
    ['id' => 'ember', 'name' => 'Ember'] + $plate, ['id' => 'sweetheart', 'name' => 'Sweetheart'] + $plate, ['id' => 'aurora', 'name' => 'Aurora'] + $plate,
    ['id' => 'royal', 'name' => 'Royal'] + $plate, ['id' => 'royal-court', 'name' => 'Royal Court', 'look' => 'royal'] + $plate,
    ['id' => 'kindred', 'name' => 'Kindred', 'earned' => true] + $plate,
]]));
foreach (['ember', 'sweetheart', 'royal', 'kindred'] as $id) {
    file_put_contents($aged . '/' . $id . '.psrptpack', 'PSPK');
}
$looks_of = function (string $sweetheart) use ($aged, $lib): array {
    file_put_contents($aged . '/looks.json', json_encode(['looks' => [
        ['id' => 'ember', 'name' => 'Ember'], ['id' => 'royal', 'name' => 'Royal'], ['id' => 'kindred', 'name' => 'Kindred', 'earned' => true],
        ['id' => 'sweetheart', 'name' => 'Sweetheart', 'from' => $sweetheart],
    ]]));
    [$got, $err] = $lib('$d = $in["dir"]; $plates = psrpt_looks_plates_released($d, psrpt_looks_released($d));
        $sold = []; foreach (["ember", "sweetheart", "royal", "kindred"] as $l) { $sold[$l] = psrpt_looks_look_pieces($d, $l)["plate"]; }
        return ["looks" => array_map(fn ($p) => $p["look"] ?? "", $plates), "sold" => $sold];', ['dir' => $aged]);
    return [$got['looks'] ?? null, $got['sold'] ?? null, $err];
};
[$before, , $err] = $looks_of(gmdate('Y-m-d', time() + 2 * 86400));
check('a nameplate older than its look\'s set is listed with its look (Ember)', ($before['ember'] ?? null) === 'ember' && trim($err) === '', [$before, $err]);
check('before its look\'s day it stays listed, without the look (Sweetheart)', ($before['sweetheart'] ?? null) === '', $before);
[$after, $sold, $err] = $looks_of(gmdate('Y-m-d'));
check('and with it from that day on', ($after['sweetheart'] ?? null) === 'sweetheart' && ($after['ember'] ?? null) === 'ember' && trim($err) === '', [$after, $err]);
check('one without a look, one whose look has its own and Kindred\'s stay without', array_diff_key($after ?? [], ['ember' => 1, 'sweetheart' => 1])
    === ['aurora' => '', 'royal' => '', 'royal-court' => 'royal', 'kindred' => ''], $after);
check('the list and a full set\'s code name the same nameplate for a look', $sold === ['ember' => 'ember', 'sweetheart' => 'sweetheart', 'royal' => 'royal-court', 'kindred' => ''],
    $sold);

// An id longer than a whole set may wear (16 letters: skin, nameplate and entrance with their proofs in one
// Hello) is left out of every list, without a word (the file writes no log: the site's rule)
$short = 'aaaaaaaa-bbbbbbb';
$long = 'aaaaaaaa-bbbbbbbb';
$lists = $work . '/idlen';
@mkdir($lists);
file_put_contents($lists . '/looks.json', json_encode(['looks' => [['id' => $short, 'name' => 'S'], ['id' => $long, 'name' => 'L']]]));
file_put_contents($lists . '/skins.json', json_encode(['skins' => [['id' => $short, 'name' => 'S'], ['id' => $long, 'name' => 'L']]]));
file_put_contents($lists . '/emotes.json', json_encode(['emotes' => [['id' => $short], ['id' => $long]]]));
file_put_contents($lists . '/entrances.json', json_encode(['entrances' => [['id' => $short], ['id' => $long]]]));
$plate = ['from' => '2026-01-01', 'ring' => ['#ffffff', '#000000'], 'text' => ['#ffffff', '#cccccc'], 'glow' => '#ffffff'];
file_put_contents($lists . '/plates.json', json_encode(['plates' => [['id' => $short] + $plate, ['id' => $long] + $plate]]));
$lib = proc_open([PHP_BINARY, '-r', 'define("PSRPT_LOOKS_LIBRARY", true); require $argv[1]; $d = $argv[2];'
    . ' echo json_encode([array_keys(psrpt_looks_list($d)), array_keys(psrpt_looks_skins_list($d)), array_keys(psrpt_looks_emotes_list($d)),'
    . ' array_keys(psrpt_looks_entrances_list($d, [])), array_keys(psrpt_looks_plates_released($d, []))]);',
    $work . '/site/psrpt_looks.php', $lists], [0 => ['file', '/dev/null', 'r'], 1 => ['pipe', 'w'], 2 => ['pipe', 'w']], $pipes);
$said = (string) stream_get_contents($pipes[1]);
$logged = (string) stream_get_contents($pipes[2]);
fclose($pipes[1]);
fclose($pipes[2]);
proc_close($lib);
$kept = json_decode($said, true);
check('a 16-letter id is kept in every list', is_array($kept) && count($kept) === 5
    && count(array_filter($kept, fn ($ids) => $ids === [$short])) === 5, [$said, $logged]);
check('a 17-letter id is left out of every list, and nothing is logged', strpos($said, $long) === false
    && trim($logged) === '', $logged);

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
