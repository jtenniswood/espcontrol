import io
from contextlib import redirect_stderr, redirect_stdout
from email.message import Message
from pathlib import Path
from struct import pack, unpack, unpack_from
from tempfile import TemporaryDirectory
from unittest import TestCase, main
from unittest.mock import patch
from zlib import crc32, decompress

from capture import fetch_frame, frame_png, main as capture_main


class FrameResponse(io.BytesIO):
    def __init__(self, pixels, geometry):
        super().__init__(pixels)
        self.headers = Message()
        self.headers["Content-Type"] = "application/octet-stream"
        self.headers["X-Frame-Geometry"] = geometry


class CaptureTest(TestCase):
    def test_rgb565_colors_and_rotation(self):
        # An asymmetric frame catches both the direction and the dimension swap.
        pixels = pack(">6H", 0xF800, 0x07E0, 0x001F, 0xFFFF, 0, 0x8410)
        colors = [b"\xff\0\0", b"\0\xff\0", b"\0\0\xff", b"\xff\xff\xff",
                  b"\0\0\0", bytes((132, 130, 132))]
        cases = {
            0: ((3, 2), [[0, 1, 2], [3, 4, 5]]),
            90: ((2, 3), [[2, 5], [1, 4], [0, 3]]),
            180: ((3, 2), [[5, 4, 3], [2, 1, 0]]),
            270: ((2, 3), [[3, 0], [4, 1], [5, 2]]),
        }
        for rotation, (dimensions, rows) in cases.items():
            with self.subTest(rotation=rotation):
                chunks = self.read_png(frame_png(3, 2, rotation, pixels))
                self.assertEqual(unpack(">IIBBBBB", chunks[b"IHDR"]), (*dimensions, 8, 2, 0, 0, 0))
                expected = b"".join(b"\0" + b"".join(colors[index] for index in row) for row in rows)
                self.assertEqual(decompress(chunks[b"IDAT"]), expected)

    def read_png(self, png):
        self.assertEqual(png[:8], b"\x89PNG\r\n\x1a\n")
        offset = 8
        chunks = {}
        while offset < len(png):
            length, kind = unpack_from(">I4s", png, offset)
            data = png[offset + 8:offset + 8 + length]
            self.assertEqual(unpack_from(">I", png, offset + 8 + length)[0], crc32(kind + data))
            chunks[kind] = data
            offset += 12 + length
        self.assertEqual(list(chunks), [b"IHDR", b"IDAT", b"IEND"])
        return chunks

    @patch("capture.build_opener")
    def test_fetches_raw_frame_from_capture_endpoint(self, build_opener):
        opener = build_opener.return_value
        opener.open.return_value = FrameResponse(b"\x12\x34", "1,1,0")
        self.assertEqual(fetch_frame("espcontrol-4inch-s3.local"), (1, 1, 0, b"\x12\x34"))
        opener.open.assert_called_once_with("http://espcontrol-4inch-s3.local/display-test/frame", timeout=10)

    @patch("capture.build_opener")
    def test_rejects_wrong_frame_lengths(self, build_opener):
        for pixels in (b"\x12", b"\x12\x34\x56"):
            with self.subTest(length=len(pixels)):
                build_opener.return_value.open.return_value = FrameResponse(pixels, "1,1,0")
                with self.assertRaisesRegex(ValueError, "incomplete or oversized"):
                    fetch_frame("espcontrol-4inch-s3.local")


    @patch("sys.argv", ["capture.py", "espcontrol-4inch-s3.local", "light-modal"])
    @patch("capture.fetch_frame", return_value=(1, 1, 0, b"\xf8\x00"))
    def test_saves_png_and_preserves_it_on_repeat(self, fetch_frame_mock):
        with TemporaryDirectory() as folder:
            output_directory = Path(folder) / "images"
            with patch("capture.OUTPUT_DIRECTORY", output_directory):
                with redirect_stdout(io.StringIO()):
                    capture_main()
                output = output_directory / "light-modal.png"
                original = output.read_bytes()
                self.read_png(original)

                with self.assertRaises(SystemExit) as error, redirect_stderr(io.StringIO()):
                    capture_main()
                self.assertEqual(error.exception.code, 1)
                self.assertEqual(output.read_bytes(), original)
                fetch_frame_mock.assert_called_once_with("espcontrol-4inch-s3.local")


if __name__ == "__main__":
    main()
