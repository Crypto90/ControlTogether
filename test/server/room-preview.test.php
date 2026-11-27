<?php
// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// A room link's preview (server/links/psrpt_room_preview.php) as a server runs it, next to the room
// links (psrpt_links.php) it reads: the preview tags and the picture for a name the room links know,
// only its name in them, the page's own preview for any other name, people sent on to the page as
// "#r=<name>", the picture drawn once and kept, gone with the link; and without what it draws with,
// the page's own picture.
//
//   php test/server/room-preview.test.php
//
// Needs PHP with sodium (for a supporter key of its own) and GD with FreeType and JPEG.

declare(strict_types=1);

$root = dirname(__DIR__, 2);
if (!function_exists('imagettftext') || !function_exists('imagejpeg') || !function_exists('sodium_crypto_sign_keypair')) {
    echo "this PHP has no GD with FreeType and JPEG, or no sodium\n";
    exit(1);
}
$work = sys_get_temp_dir() . '/psrpt-room-preview-test-' . bin2hex(random_bytes(4));
mkdir($work . '/site/psrpt_room_preview', 0700, true);
mkdir($work . '/site/bare', 0700, true);
copy($root . '/server/links/psrpt_links.php', $work . '/site/psrpt_links.php');
copy($root . '/server/links/psrpt_room_preview.php', $work . '/site/psrpt_room_preview.php');
foreach (glob($root . '/server/links/psrpt_room_preview/*') ?: [] as $file) {
    copy($file, $work . '/site/psrpt_room_preview/' . basename($file));
}
// The same file without what it draws with
copy($root . '/server/links/psrpt_room_preview.php', $work . '/site/bare/psrpt_room_preview.php');

$pair = sodium_crypto_sign_keypair();
$secret = sodium_crypto_sign_secretkey($pair);
$b64 = fn(string $bin): string => rtrim(strtr(base64_encode($bin), '+/', '-_'), '=');
$key = function (string $id, int $exp) use ($secret, $b64): string {
    $payload = '{"v":1,"id":"' . $id . '","exp":' . $exp . '}';
    return 'psrpt-s1.' . $b64($payload) . '.' . $b64(sodium_crypto_sign_detached($payload, $secret));
};
file_put_contents($work . '/site/psrpt_links.config.php', "<?php return ['PSRPT_LINKS_DIR' => " . var_export($work . '/links', true)
    . ", 'PSRPT_SUPPORTER_PUBKEY' => " . var_export($b64(sodium_crypto_sign_publickey($pair)), true) . "];\n");
$preview_config = "<?php return ['PSRPT_LINKS_DIR' => " . var_export($work . '/links', true)
    . ", 'PSRPT_ROOM_PREVIEW_DIR' => " . var_export($work . '/previews', true) . "];\n";
file_put_contents($work . '/site/psrpt_room_preview.config.php', $preview_config);
file_put_contents($work . '/site/bare/psrpt_room_preview.config.php', str_replace("/previews'", "/previews-bare'", $preview_config));

$socket = stream_socket_server('tcp://127.0.0.1:0');
$name = (string) stream_socket_get_name($socket, false);
fclose($socket);
$port = (int) substr((string) strrchr($name, ':'), 1);
$log = $work . '/server.log';
$process = proc_open([PHP_BINARY, '-d', 'display_errors=0', '-d', 'log_errors=1', '-d', 'error_reporting=-1', '-S', '127.0.0.1:' . $port, '-t', $work . '/site'],
    [0 => ['file', '/dev/null', 'r'], 1 => ['file', $log, 'a'], 2 => ['file', $log, 'a']], $pipes, null,
    ['PSRPT_LINKS_DIR' => '', 'PSRPT_ROOM_PREVIEW_DIR' => ''] + getenv());
for ($i = 0; $i < 100; $i++) {
    $probe = @fsockopen('127.0.0.1', $port, $errno, $error, 0.2);
    if ($probe) {
        fclose($probe);
        break;
    }
    usleep(50000);
}
$base = 'http://127.0.0.1:' . $port;
$links = $base . '/psrpt_links.php';
$preview = $base . '/psrpt_room_preview.php';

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

/** ['status' => int, 'type' => Content-Type, 'headers' => list, 'body' => string], as a chat app's fetcher asks. */
function fetch(string $url, string $method = 'GET', array $fields = []): array
{
    $context = stream_context_create(['http' => ['method' => $method, 'ignore_errors' => true, 'timeout' => 20, 'follow_location' => 0,
        'header' => "User-Agent: Mozilla/5.0 (compatible; Discordbot/2.0; +https://discordapp.com)\r\nContent-Type: application/x-www-form-urlencoded",
        'content' => $method === 'POST' ? http_build_query($fields) : '']]);
    $stream = @fopen($url, 'r', false, $context);
    if ($stream === false) {
        return ['status' => 0, 'type' => '', 'headers' => [], 'body' => ''];
    }
    $body = (string) stream_get_contents($stream);
    $headers = stream_get_meta_data($stream)['wrapper_data'] ?? [];
    fclose($stream);
    $status = 0;
    $type = '';
    foreach ($headers as $line) {
        if (is_string($line) && preg_match('/^HTTP\/\S+\s+([0-9]{3})/', $line, $m)) {
            $status = (int) $m[1];
        } elseif (is_string($line) && stripos($line, 'Content-Type:') === 0) {
            $type = trim(substr($line, 13));
        }
    }
    return ['status' => $status, 'type' => $type, 'headers' => $headers, 'body' => $body];
}

/** The content of a preview tag, by its property or name. */
function tag(string $html, string $key): ?string
{
    if (!preg_match('/<meta (?:property|name)="' . preg_quote($key, '/') . '" content="([^"]*)">/', $html, $m)) {
        return null;
    }
    return html_entity_decode($m[1], ENT_QUOTES | ENT_HTML5, 'UTF-8');
}

$invite = 'psrpt://-/AAAAAAAAAAAAAAAAAAAAAA?meet=https://gamernova.net/api/psrpt_meet.php';
$web = 'https://play.gamernova.net/#AAAAAAAAAAAAAAAAAAAAAA?n=Crypto90&c=ps5';
$r = fetch($links, 'POST', ['v' => '1', 'action' => 'set', 'name' => 'crypto90', 'key' => $key('a1a1a1a1a1a1a1a1', time() + 3600),
    'invite' => $invite, 'web' => $web]);
check('a supporter has the room link crypto90', $r['status'] === 200, $r['body']);

// The page for a chat app: the room's name, nothing of the session, and on to the page
$r = fetch($preview . '/crypto90');
$html = $r['body'];
check('its preview answers 200 as HTML', $r['status'] === 200 && strpos($r['type'], 'text/html') === 0, [$r['status'], $r['type']]);
check('the title names the room', tag($html, 'og:title') === "crypto90\u{2019}s room \u{00b7} ControlTogether", tag($html, 'og:title'));
check('and the twitter title too', tag($html, 'twitter:title') === tag($html, 'og:title'));
check('the words', tag($html, 'og:description') === 'Join from your browser or the app, whenever crypto90 plays.', tag($html, 'og:description'));
check('the link itself', tag($html, 'og:url') === 'https://play.controltogether.com/r/crypto90', tag($html, 'og:url'));
$image = (string) tag($html, 'og:image');
check('a picture of its own, by the design\'s version', preg_match('#^https://play\.controltogether\.com/r/crypto90\.jpg\?v=[0-9a-f]{16}$#', $image) === 1, $image);
check('a large one', tag($html, 'twitter:card') === 'summary_large_image' && tag($html, 'og:image:width') === '1200'
    && tag($html, 'og:image:height') === '630' && tag($html, 'og:image:type') === 'image/jpeg' && tag($html, 'twitter:image') === $image);
check('people go on to the page', strpos($html, '<meta http-equiv="refresh" content="0; url=https://play.controltogether.com/#r=crypto90">') !== false, $html);
check('with a link as well', strpos($html, "<a href=\"https://play.controltogether.com/#r=crypto90\">Open crypto90\u{2019}s room</a>") !== false, $html);
check('nothing of the session in it', strpos($html, 'psrpt://') === false && strpos($html, 'AAAAAAAA') === false
    && strpos($html, 'Crypto90') === false && strpos($html, 'ps5') === false && !preg_match('/open now|\bplayers?\b|\bsince\b/i', $html), $html);
check('nobody indexes it', strpos($html, '<meta name="robots" content="noindex">') !== false);
$headers = implode("\n", $r['headers']);
check('it loads nothing', stripos($headers, "Content-Security-Policy: default-src 'none'") !== false, $headers);
check('it sets no cookie', stripos($headers, 'Set-Cookie') === false, $headers);

// The picture: 1200 x 630, small enough for every chat app, drawn once and kept
$r = fetch($preview . '/crypto90.jpg?v=' . substr($image, -16));
$size = $r['body'] !== '' ? @getimagesizefromstring($r['body']) : false;
check('the picture is a JPEG of 1200 x 630', $r['status'] === 200 && $r['type'] === 'image/jpeg' && is_array($size)
    && $size[0] === 1200 && $size[1] === 630, [$r['status'], $r['type'], $size]);
check('under 300 KB', strlen($r['body']) > 10000 && strlen($r['body']) < 300 * 1024, strlen($r['body']));
$kept = glob($work . '/previews/*.jpg') ?: [];
check('kept once, under a hash, never the name', count($kept) === 1 && preg_match('/^[0-9a-f]{64}\.jpg$/', basename($kept[0])) === 1, $kept);
check('the folder is never served', is_file($work . '/previews/.htaccess'));
$small_letters = $r['body'];
$again = fetch($preview . '/crypto90.jpg');
check('asked again, the same picture', $again['status'] === 200 && $again['body'] === $r['body']);
$query = fetch($preview . '?name=crypto90&picture=1');
check('also with ?name=', $query['status'] === 200 && $query['body'] === $r['body']);
$head = fetch($preview . '/crypto90.jpg', 'HEAD');
check('HEAD has no body', $head['status'] === 200 && $head['body'] === '', [$head['status'], strlen($head['body'])]);
$page_query = fetch($preview . '?name=crypto90');
check('the page also with ?name=', tag($page_query['body'], 'og:title') === tag($html, 'og:title'));

// A name nobody has: the page's own preview, 200 all the same, and no picture
$r = fetch($preview . '/nobody-here');
check('a name nobody has: 200', $r['status'] === 200, $r['status']);
check('... with the page\'s own preview', tag($r['body'], 'og:title') === 'Play together from your browser'
    && tag($r['body'], 'og:image') === 'https://play.controltogether.com/img/og.png' && tag($r['body'], 'og:url') === 'https://play.controltogether.com/', $r['body']);
check('... and on to the page, which says so', strpos($r['body'], 'url=https://play.controltogether.com/#r=nobody-here"') !== false, $r['body']);
$r = fetch($preview . '/nobody-here.jpg');
check('... no picture of its own: the page\'s', $r['status'] === 302 && strpos(implode("\n", $r['headers']), 'Location: https://play.controltogether.com/img/og.png') !== false, $r['headers']);
check('nothing drawn for it', count(glob($work . '/previews/*.jpg') ?: []) === 1);

// What is no room link's name at all
foreach (['/Crypto%2090', '/ab', '/-nico', '/ni--co', '/crypto90/more', '/..%2F..%2Fetc', '/%3Cscript%3E', '/crypto90.png'] as $path) {
    $r = fetch($preview . $path);
    // PHP's own server answers a path that climbs out of its folder itself
    check("no name: $path", $r['status'] === 404 && ($path === '/..%2F..%2Fetc' || tag($r['body'], 'og:title') === 'Play together from your browser')
        && stripos($r['body'], '<script') === false, [$r['status'], $r['body']]);
}
$r = fetch($preview . '?name=' . rawurlencode('"><script>alert(1)</script>'));
check('a name that tries to break out of the page', $r['status'] === 404 && strpos($r['body'], '<script') === false, $r['body']);
$r = fetch($preview . '/ni--co.jpg');
check('no picture for what is no name', $r['status'] === 404, $r['status']);
$r = fetch($preview . '/crypto90', 'POST', ['x' => '1']);
check('only GET and HEAD', $r['status'] === 405, $r['status']);

// The support ends: the page's own preview again, and the picture goes
$r = fetch($links, 'POST', ['v' => '1', 'action' => 'set', 'name' => 'short-lived', 'key' => $key('b2b2b2b2b2b2b2b2', time() + 2), 'invite' => $invite]);
check('a link whose support ends soon', $r['status'] === 200, $r['body']);
check('has its picture meanwhile', fetch($preview . '/short-lived.jpg')['status'] === 200);
check('two pictures kept', count(glob($work . '/previews/*.jpg') ?: []) === 2);
sleep(3);
$r = fetch($preview . '/short-lived');
check('after it ended: the page\'s own preview', $r['status'] === 200 && tag($r['body'], 'og:title') === 'Play together from your browser', $r['body']);
check('and the page\'s picture', fetch($preview . '/short-lived.jpg')['status'] === 302);
check('which is gone from the folder', count(glob($work . '/previews/*.jpg') ?: []) === 1);

// Without what it draws with: the room's words, the page's own picture
$r = fetch($base . '/bare/psrpt_room_preview.php/crypto90');
check('without its pictures and fonts: the room\'s words', tag($r['body'], 'og:title') === "crypto90\u{2019}s room \u{00b7} ControlTogether", $r['body']);
check('... with the page\'s own picture', tag($r['body'], 'og:image') === 'https://play.controltogether.com/img/og.png'
    && tag($r['body'], 'og:image:type') === 'image/png', tag($r['body'], 'og:image'));
check('... and no picture of its own', fetch($base . '/bare/psrpt_room_preview.php/crypto90.jpg')['status'] === 302);

// The owner's spelling: what the preview says and draws; the addresses stay in small letters
$r = fetch($links, 'POST', ['v' => '1', 'action' => 'set', 'name' => 'crypto90', 'key' => $key('a1a1a1a1a1a1a1a1', time() + 3600),
    'invite' => $invite, 'web' => $web, 'spelling' => 'Crypto90']);
check('the owner spells it Crypto90', $r['status'] === 200, $r['body']);
$spelt = fetch($preview . '/crypto90');
$html = $spelt['body'];
check('the title as the owner spells it', tag($html, 'og:title') === "Crypto90\u{2019}s room \u{00b7} ControlTogether", tag($html, 'og:title'));
check('the words too', tag($html, 'og:description') === 'Join from your browser or the app, whenever Crypto90 plays.', tag($html, 'og:description'));
check('and the picture\'s words', tag($html, 'og:image:alt') === "Crypto90\u{2019}s room on ControlTogether. Join from your browser or the app.", tag($html, 'og:image:alt'));
check('the link stays in small letters', tag($html, 'og:url') === 'https://play.controltogether.com/r/crypto90', tag($html, 'og:url'));
$spelt_image = (string) tag($html, 'og:image');
check('a picture of its own, at an address of its own', preg_match('#^https://play\.controltogether\.com/r/crypto90\.jpg\?v=[0-9a-f]{16}$#', $spelt_image) === 1
    && $spelt_image !== $image, [$spelt_image, $image]);
check('on to the page in small letters', strpos($html, '<meta http-equiv="refresh" content="0; url=https://play.controltogether.com/#r=crypto90">') !== false
    && strpos($html, "<a href=\"https://play.controltogether.com/#r=crypto90\">Open Crypto90\u{2019}s room</a>") !== false, $html);
$typed = fetch($preview . '/CRYPTO90');
check('the link typed with capitals is the same room', $typed['status'] === 200 && $typed['body'] === $spelt['body'], [$typed['status'], tag($typed['body'], 'og:title')]);
$r = fetch($preview . '/Crypto90.jpg');
check('its picture is drawn anew', $r['status'] === 200 && $r['type'] === 'image/jpeg' && $r['body'] !== $small_letters, [$r['status'], strlen($r['body'])]);
check('... and kept next to the other', count(glob($work . '/previews/*.jpg') ?: []) === 2);
file_put_contents($work . '/spelt.jpg', $r['body']);

// The room links' folder is only read
$before = [];
foreach (glob($work . '/links/*') ?: [] as $file) {
    $before[$file] = md5_file($file);
}
fetch($preview . '/crypto90');
fetch($preview . '/crypto90.jpg');
$after = [];
foreach (glob($work . '/links/*') ?: [] as $file) {
    $after[$file] = md5_file($file);
}
check('the room links\' folder is not changed', $before === $after);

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
