import json
import os
import tempfile
import unittest
import wave

import ntgcalls

CHAT_ID = -1001234567890


class TestStatic(unittest.TestCase):
    def test_ping(self):
        self.assertEqual(ntgcalls.NTgCalls.ping(), 'pong')

    def test_protocol(self):
        protocol = ntgcalls.NTgCalls.get_protocol()
        self.assertEqual(
            protocol.library_versions, ['8.0.0', '9.0.0', '12.0.0', '13.0.0']
        )
        self.assertEqual((protocol.min_layer, protocol.max_layer), (92, 92))
        self.assertTrue(protocol.udp_p2p)
        self.assertTrue(protocol.udp_reflector)

    def test_media_devices(self):
        try:
            devices = ntgcalls.NTgCalls.get_media_devices()
        except ntgcalls.MediaDeviceError as e:
            self.skipTest(f'No audio server available: {e}')
        for kind in ('microphone', 'speaker', 'camera', 'screen'):
            for device in getattr(devices, kind):
                self.assertIsInstance(device.name, str)
                self.assertIsInstance(device.metadata, str)

    def test_description_defaults(self):
        audio = ntgcalls.AudioDescription(
            ntgcalls.MediaSource.FILE, 48000, 2, 'input.ogg', False
        )
        self.assertEqual(
            (audio.sample_rate, audio.channel_count, audio.input),
            (48000, 2, 'input.ogg'),
        )
        self.assertIsNone(audio.format)
        self.assertIsNone(audio.bitrate)
        self.assertIsNone(audio.max_delay_ms)
        video = ntgcalls.VideoDescription(
            ntgcalls.MediaSource.FILE,
            1280,
            720,
            30,
            'input.mkv',
            False,
            format=ntgcalls.Format.I420,
        )
        self.assertEqual(
            (video.width, video.height, video.fps), (1280, 720, 30)
        )
        self.assertEqual(video.format, ntgcalls.Format.I420)
        self.assertIsNone(video.decoder)
        self.assertIsNone(video.encoder)
        self.assertIsNone(video.hdr)
        self.assertIsNone(video.adaptive_fps)

    def test_video_acceleration(self):
        video = ntgcalls.VideoDescription(
            ntgcalls.MediaSource.FILE,
            3840,
            2160,
            30,
            'input.mkv',
            False,
            decoder='vaapi:0',
            encoder='software',
            hdr=ntgcalls.HdrMapping.CPU,
        )
        self.assertEqual(
            (video.decoder, video.encoder), ('vaapi:0', 'software')
        )
        self.assertEqual(video.hdr, ntgcalls.HdrMapping.CPU)

    def test_fixed_fps(self):
        video = ntgcalls.VideoDescription(
            ntgcalls.MediaSource.FILE,
            1920,
            1080,
            60,
            'input.mkv',
            False,
            adaptive_fps=False,
        )
        self.assertFalse(video.adaptive_fps)


class TestGpus(unittest.IsolatedAsyncioTestCase):
    async def test_software_listed_last(self):
        gpus = await ntgcalls.NTgCalls.get_gpus()
        self.assertGreater(len(gpus), 0)
        software = gpus[-1]
        self.assertTrue(software.is_software)
        self.assertEqual(software.id, 'software')
        self.assertTrue(software.name)
        self.assertIn('VP8', software.decoders)
        self.assertIn('VP8', software.encoders)
        self.assertIn('H264', software.encoders)

    async def test_gpu_ids(self):
        for gpu in (await ntgcalls.NTgCalls.get_gpus())[:-1]:
            self.assertFalse(gpu.is_software)
            self.assertRegex(gpu.id, r'^[a-z0-9]+:\d+$')
            self.assertIsInstance(gpu.name, str)
            self.assertTrue(gpu.decoders or gpu.encoders)


class TestMediaInfo(unittest.IsolatedAsyncioTestCase):
    async def test_probe_wav(self):
        path = os.path.join(tempfile.mkdtemp(), 'tone.wav')
        with wave.open(path, 'wb') as file:
            file.setnchannels(2)
            file.setsampwidth(2)
            file.setframerate(48000)
            file.writeframes(bytes(48000 * 4))
        info = await ntgcalls.NTgCalls.get_media_info(
            path, ntgcalls.StreamMode.CAPTURE
        )
        self.assertEqual(info.container, 'wav')
        self.assertEqual(
            (info.audio.codec, info.audio.sample_rate, info.audio.channels),
            ('pcm_s16le', 48000, 2),
        )
        self.assertTrue(info.audio.supported)
        self.assertFalse(info.audio.passthrough)
        self.assertIsNone(info.video)
        self.assertEqual(info.duration_ms, 1000)

    async def test_probe_missing_file(self):
        with self.assertRaises(ntgcalls.FileError):
            await ntgcalls.NTgCalls.get_media_info(
                os.path.join(tempfile.gettempdir(), 'ntgcalls-missing.mp3'),
                ntgcalls.StreamMode.CAPTURE,
            )

    async def test_output_info(self):
        info = await ntgcalls.NTgCalls.get_media_info(
            'record.ogg', ntgcalls.StreamMode.PLAYBACK
        )
        self.assertEqual((info.container, info.audio.codec), ('ogg', 'opus'))
        self.assertTrue(info.audio.passthrough)
        self.assertIsNone(info.video)
        info = await ntgcalls.NTgCalls.get_media_info(
            'record.m4a', ntgcalls.StreamMode.PLAYBACK
        )
        self.assertEqual(info.audio.codec, 'aac')
        self.assertFalse(info.audio.passthrough)
        self.assertTrue(info.video.supported)
        info = await ntgcalls.NTgCalls.get_media_info(
            'record.mp3', ntgcalls.StreamMode.PLAYBACK
        )
        self.assertIsNone(info.audio)
        self.assertIsNone(info.video)


class TestGroupCall(unittest.IsolatedAsyncioTestCase):
    async def asyncSetUp(self):
        self.calls = ntgcalls.NTgCalls()

    async def asyncTearDown(self):
        await self.calls.stop(CHAT_ID)

    async def test_join_params(self):
        params = json.loads(await self.calls.create_call(CHAT_ID))
        self.assertTrue(params['ufrag'])
        self.assertTrue(params['pwd'])
        self.assertEqual(params['fingerprints'][0]['hash'], 'sha-256')
        self.assertTrue(params['ssrc'])

    async def test_call_registry(self):
        await self.calls.create_call(CHAT_ID)
        self.assertIn(CHAT_ID, await self.calls.calls())
        self.assertEqual(
            await self.calls.get_call_type(CHAT_ID), ntgcalls.CallType.GROUP
        )
        self.assertEqual(
            await self.calls.get_connection_mode(CHAT_ID),
            ntgcalls.ConnectionMode.NONE,
        )
        await self.calls.stop(CHAT_ID)
        self.assertNotIn(CHAT_ID, await self.calls.calls())

    async def test_duplicate_call(self):
        await self.calls.create_call(CHAT_ID)
        with self.assertRaises(ntgcalls.ConnectionError):
            await self.calls.create_call(CHAT_ID)

    async def test_unknown_call(self):
        with self.assertRaises(ntgcalls.ConnectionNotFound):
            await self.calls.mute(CHAT_ID)
        with self.assertRaises(ntgcalls.ConnectionNotFound):
            await self.calls.set_stream_sources(
                CHAT_ID,
                ntgcalls.StreamMode.CAPTURE,
                ntgcalls.MediaDescription(),
            )

    async def test_invalid_join_response(self):
        await self.calls.create_call(CHAT_ID)
        with self.assertRaises(ntgcalls.TransportParseException):
            await self.calls.connect(CHAT_ID, 'not json', False)
        with self.assertRaises(ntgcalls.TransportParseException):
            await self.calls.connect(CHAT_ID, '{}', False)

    async def test_invalid_formats(self):
        await self.calls.create_call(CHAT_ID)
        with self.assertRaises(ntgcalls.InvalidParams):
            await self.calls.set_stream_sources(
                CHAT_ID,
                ntgcalls.StreamMode.CAPTURE,
                ntgcalls.MediaDescription(
                    microphone=ntgcalls.AudioDescription(
                        ntgcalls.MediaSource.FILE,
                        48000,
                        2,
                        'input.raw',
                        False,
                        format=ntgcalls.Format.I420,
                    ),
                ),
            )
        with self.assertRaises(ntgcalls.InvalidParams):
            await self.calls.set_stream_sources(
                CHAT_ID,
                ntgcalls.StreamMode.CAPTURE,
                ntgcalls.MediaDescription(
                    camera=ntgcalls.VideoDescription(
                        ntgcalls.MediaSource.FILE,
                        1280,
                        720,
                        30,
                        'input.raw',
                        False,
                        format=ntgcalls.Format.PCM,
                    ),
                ),
            )
        with self.assertRaises(ntgcalls.InvalidParams):
            await self.calls.set_stream_sources(
                CHAT_ID,
                ntgcalls.StreamMode.PLAYBACK,
                ntgcalls.MediaDescription(
                    camera=ntgcalls.VideoDescription(
                        ntgcalls.MediaSource.FILE, 0, 0, 0, 'output.mkv', False
                    ),
                ),
            )

    async def test_missing_file(self):
        await self.calls.create_call(CHAT_ID)
        path = os.path.join(
            tempfile.gettempdir(), 'ntgcalls-missing-input.raw'
        )
        with self.assertRaises(ntgcalls.FileError):
            await self.calls.set_stream_sources(
                CHAT_ID,
                ntgcalls.StreamMode.CAPTURE,
                ntgcalls.MediaDescription(
                    microphone=ntgcalls.AudioDescription(
                        ntgcalls.MediaSource.FILE,
                        48000,
                        2,
                        path,
                        False,
                        format=ntgcalls.Format.PCM,
                    ),
                ),
            )

    async def test_controls_before_connecting(self):
        await self.calls.create_call(CHAT_ID)
        self.assertTrue(await self.calls.mute(CHAT_ID))
        self.assertTrue(await self.calls.unmute(CHAT_ID))
        self.assertEqual(
            await self.calls.time(CHAT_ID, ntgcalls.StreamMode.CAPTURE), 0
        )

    async def test_incoming_video_without_ssrcs(self):
        await self.calls.create_call(CHAT_ID)
        self.assertEqual(
            await self.calls.add_incoming_video(CHAT_ID, 1, 'empty', []), 0
        )
        self.assertEqual(
            await self.calls.add_incoming_video(
                CHAT_ID,
                1,
                'empty-groups',
                [ntgcalls.SsrcGroup('SIM', []), ntgcalls.SsrcGroup('FID', [])],
            ),
            0,
        )
        self.assertEqual(
            await self.calls.add_incoming_video(
                CHAT_ID, 2, 'single', [ntgcalls.SsrcGroup('FID', [31, 32])]
            ),
            31,
        )
        self.assertEqual(
            await self.calls.add_incoming_video(
                CHAT_ID,
                3,
                'simulcast',
                [
                    ntgcalls.SsrcGroup('SIM', [41, 42, 43]),
                    ntgcalls.SsrcGroup('FID', [41, 44]),
                ],
            ),
            41,
        )


class TestPrivateCall(unittest.IsolatedAsyncioTestCase):
    async def asyncSetUp(self):
        self.calls = ntgcalls.NTgCalls()
        await self.calls.create_p2p_call(1)

    async def asyncTearDown(self):
        await self.calls.stop(1)

    async def test_call_type(self):
        self.assertEqual(
            await self.calls.get_call_type(1), ntgcalls.CallType.P2P
        )

    async def test_connect_without_key(self):
        with self.assertRaises(ntgcalls.ConnectionNotFound):
            await self.calls.connect_p2p(1, [], ['8.0.0'], True, None)

    async def test_unsupported_version(self):
        await self.calls.skip_exchange(1, bytes(256), True)
        with self.assertRaises(ntgcalls.SignalingUnsupported):
            await self.calls.connect_p2p(1, [], ['1.0.0'], True, None)

    async def test_invalid_dh_config(self):
        for g, p in ((2, b'\x07'), (1, b'\xff' * 256), (9, b'\xff' * 256)):
            with self.assertRaises(ntgcalls.InvalidParams):
                await self.calls.init_exchange(
                    1, ntgcalls.DhConfig(g, p, os.urandom(256)), None
                )


if __name__ == '__main__':
    unittest.main()
