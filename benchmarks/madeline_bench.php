<?php

declare(strict_types=1);

use danog\MadelineProto\LocalFile;
use danog\MadelineProto\MediaDestination;
use danog\MadelineProto\Settings;
use danog\MadelineProto\Settings\AppInfo;
use danog\MadelineProto\SimpleEventHandler;

/*
 * Load MadelineProto.
 *
 * The official Docker image provides PHP and its extensions,
 * but MadelineProto itself must still be loaded.
 */
$bootstrap = __DIR__ . '/madeline.php';

if (!file_exists($bootstrap)) {
    if (!@copy(
        'https://phar.madelineproto.xyz/madeline.php',
        $bootstrap
    )) {
        throw new RuntimeException(
            'Unable to download MadelineProto bootstrap.'
        );
    }
}

require_once $bootstrap;

/*
 * CLI arguments.
 */
function parseArguments(array $argv): array
{
    $options = [
        'session' => 'bench',
        'workdir' => __DIR__,
        'seconds' => 40,
    ];

    $positionals = [];

    for ($i = 1; $i < count($argv); $i++) {
        $arg = $argv[$i];

        if (!str_starts_with($arg, '--')) {
            $positionals[] = $arg;
            continue;
        }

        $parts = explode('=', substr($arg, 2), 2);
        $key = $parts[0];

        if (!array_key_exists($key, $options)) {
            throw new InvalidArgumentException(
                "Unknown option: --{$key}"
            );
        }

        if (isset($parts[1])) {
            $value = $parts[1];
        } else {
            if (!isset($argv[$i + 1])) {
                throw new InvalidArgumentException(
                    "Missing value for --{$key}"
                );
            }

            $value = $argv[++$i];
        }

        $options[$key] = $value;
    }

    if (count($positionals) < 2) {
        throw new InvalidArgumentException(
            'Usage: php bench_madeline.php <source> <chat...>'
        );
    }

    $seconds = filter_var(
        $options['seconds'],
        FILTER_VALIDATE_INT
    );

    if ($seconds === false || $seconds < 1) {
        throw new InvalidArgumentException(
            '--seconds must be a positive integer'
        );
    }

    $chats = array_map(
        static function (string $peer): int|string {
            if (preg_match('/^-?\d+$/D', $peer)) {
                return (int) $peer;
            }

            return $peer;
        },
        array_slice($positionals, 1)
    );

    return [
        'source' => $positionals[0],
        'chats' => $chats,
        'session' => (string) $options['session'],
        'workdir' => (string) $options['workdir'],
        'seconds' => $seconds,
    ];
}

/*
 * Process CPU time.
 */
function cpuSeconds(): float
{
    $usage = getrusage();

    return
        $usage['ru_utime.tv_sec']
        + $usage['ru_utime.tv_usec'] / 1_000_000
        + $usage['ru_stime.tv_sec']
        + $usage['ru_stime.tv_usec'] / 1_000_000;
}

/*
 * CPU time of the child processes, including the ones already reaped.
 *
 * MadelineProto starts FFmpeg to read every source that is not Ogg Opus.
 */
function childrenCpuSeconds(): float
{
    $processes = [];

    foreach (glob('/proc/[0-9]*/stat') ?: [] as $path) {
        $stat = @file_get_contents($path);

        if ($stat === false) {
            continue;
        }

        $fields = explode(' ', substr($stat, strrpos($stat, ')') + 2));

        $processes[(int) $stat] = [
            'parent' => (int) $fields[1],
            'own' => (int) $fields[11] + (int) $fields[12],
            'reaped' => (int) $fields[13] + (int) $fields[14],
        ];
    }

    $ticks = $processes[getmypid()]['reaped'];
    $pending = [getmypid()];

    while ($pending) {
        $parent = array_pop($pending);

        foreach ($processes as $pid => $process) {
            if ($process['parent'] === $parent) {
                $ticks += $process['own'] + $process['reaped'];
                $pending[] = $pid;
            }
        }
    }

    return $ticks / 100;
}

/*
 * Current resident memory.
 */
function rssBytes(): int
{
    $status = @file_get_contents('/proc/self/status');

    if (
        $status !== false &&
        preg_match(
            '/^VmRSS:\s+(\d+)\s+kB$/mi',
            $status,
            $matches
        )
    ) {
        return (int) $matches[1] * 1024;
    }

    throw new RuntimeException(
        'Unable to read process RSS from /proc/self/status.'
    );
}

/*
 * Sample CPU usage and peak RSS.
 *
 * Must be called from MadelineProto's async event loop.
 */
function sample(int $seconds): array
{
    $startCpu = cpuSeconds();
    $startChildrenCpu = childrenCpuSeconds();
    $startTime = hrtime(true);

    $peakRss = rssBytes();

    for ($i = 0; $i < $seconds; $i++) {
        \Amp\delay(1);

        $peakRss = max(
            $peakRss,
            rssBytes()
        );
    }

    $elapsed = (
        hrtime(true) - $startTime
    ) / 1_000_000_000;

    $cpu = $elapsed > 0
        ? (cpuSeconds() - $startCpu) / $elapsed * 100
        : 0.0;

    $ffmpegCpu = $elapsed > 0
        ? (childrenCpuSeconds() - $startChildrenCpu) / $elapsed * 100
        : 0.0;

    return [
        'cpu' => $cpu,
        'ffmpeg_cpu' => $ffmpegCpu,
        'rss' => $peakRss,
    ];
}

/*
 * Static benchmark configuration.
 */
final class BenchConfig
{
    public static array $config = [];
}

/*
 * Benchmark event handler.
 */
final class BenchHandler extends SimpleEventHandler
{
    public function onStart(): void
    {
        $config = BenchConfig::$config;

        /** @var list<\danog\MadelineProto\EventHandler\Calls\GroupCall> $joinedCalls */
        $joinedCalls = [];

        $exitCode = 0;

        try {
            // Initial warm-up.
            \Amp\delay(3);

            // Idle measurements.
            $idle = sample(15);

            // Join calls and start playback.
            foreach ($config['chats'] as $peer) {
                $call = $this->joinGroupCall(
                    $peer,
                    muted: false
                );

                $joinedCalls[] = $call;

                // Keep playback active by looping the source.
                $call->playOnHold(
                    MediaDestination::Camera,
                    new LocalFile($config['source'])
                );

                \Amp\delay(6);
            }

            // Stabilization.
            \Amp\delay(8);

            // Active measurements.
            $load = sample($config['seconds']);

            printf(
                "calls=%d cpu=%.2f%% ffmpeg_cpu=%.2f%% idle_cpu=%.2f%% rss_delta=%.1fMiB\n",
                count($joinedCalls),
                $load['cpu'],
                $load['ffmpeg_cpu'],
                $idle['cpu'],
                ($load['rss'] - $idle['rss']) / 1_048_576
            );

            fflush(STDOUT);

        } catch (Throwable $e) {
            fwrite(
                STDERR,
                "Benchmark failed:\n{$e}\n"
            );

            $exitCode = 1;

        } finally {
            // Stop playback and leave all calls.
            foreach ($joinedCalls as $call) {
                try {
                    $call->stop();
                    $call->leave();

                } catch (Throwable $e) {
                    fwrite(
                        STDERR,
                        "Cleanup error: {$e->getMessage()}\n"
                    );

                    $exitCode = 1;
                }
            }

            \Amp\delay(2);

            exit($exitCode);
        }
    }
}

/*
 * Prepare benchmark.
 */
$config = parseArguments($argv);

// Validate source.
$source = realpath($config['source']);

if ($source === false || !is_file($source)) {
    throw new InvalidArgumentException(
        "Source file not found: {$config['source']}"
    );
}

$config['source'] = $source;

// Create work directory.
$workdir = $config['workdir'];

if (
    !is_dir($workdir) &&
    !mkdir($workdir, 0775, true) &&
    !is_dir($workdir)
) {
    throw new RuntimeException(
        "Unable to create workdir: {$workdir}"
    );
}

$workdir = realpath($workdir) ?: $workdir;

// Prepare session filename.
$session = $config['session'];

if (!str_ends_with($session, '.madeline')) {
    $session .= '.madeline';
}

$sessionPath = $workdir
    . DIRECTORY_SEPARATOR
    . $session;

// Telegram API credentials.
$apiId = filter_var(
    getenv('TG_API_ID'),
    FILTER_VALIDATE_INT
);

$apiHash = getenv('TG_API_HASH');

if ($apiId === false || $apiId < 1 || !$apiHash) {
    throw new RuntimeException(
        'Missing or invalid TG_API_ID / TG_API_HASH.'
    );
}

// Configure MadelineProto.
$settings = new Settings();

$settings->setAppInfo(
    (new AppInfo())
        ->setApiId($apiId)
        ->setApiHash($apiHash)
);

BenchConfig::$config = $config;

// Start benchmark.
BenchHandler::startAndLoop(
    $sessionPath,
    $settings
);
