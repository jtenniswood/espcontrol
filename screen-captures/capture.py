#!/usr/bin/env python3
"""Save the current frame of an EspControl display as a lossless PNG."""

from argparse import ArgumentParser
from array import array
from http.client import HTTPException
from pathlib import Path
from struct import pack
import sys
from urllib.error import HTTPError
from urllib.parse import urlsplit, urlunsplit
from urllib.request import ProxyHandler, build_opener
from zlib import compress, crc32


CAPTURE_PATH = "/display-test/frame"
OUTPUT_DIRECTORY = Path(__file__).resolve().parent / "images"
MAX_PIXELS = 4096 * 4096
CHANNEL_5 = tuple((value * 255 + 15) // 31 for value in range(32))
CHANNEL_6 = tuple((value * 255 + 31) // 63 for value in range(64))


def frame_url(device):
    address = urlsplit(device if "://" in device else f"http://{device}")
    if (address.scheme not in {"http", "https"} or not address.hostname
            or address.username is not None or address.path not in {"", "/"}
            or address.query or address.fragment):
        raise ValueError("Enter the display's address, such as espcontrol-4inch-s3.local.")
    return urlunsplit((address.scheme, address.netloc, CAPTURE_PATH, "", ""))


def fetch_frame(device):
    # Talk directly to the display on the local network.
    opener = build_opener(ProxyHandler({}))
    with opener.open(frame_url(device), timeout=10) as response:
        geometry = response.headers.get("X-Frame-Geometry")
        if not geometry or response.headers.get_content_type() != "application/octet-stream":
            raise ValueError("This display did not return a capture frame. Check System → Diagnostics in the panel dashboard.")
        try:
            width, height, rotation = map(int, geometry.split(","))
        except ValueError:
            raise ValueError("The display returned invalid frame geometry.") from None
        if width < 1 or height < 1 or width * height > MAX_PIXELS or rotation not in {0, 90, 180, 270}:
            raise ValueError("The display returned unsupported frame dimensions or rotation.")

        expected_size = width * height * 2
        pixels = response.read(expected_size + 1)
        if len(pixels) != expected_size:
            raise ValueError("The display returned an incomplete or oversized frame. Try capturing again.")
    return width, height, rotation, pixels


def png_chunk(kind, data):
    return pack(">I", len(data)) + kind + data + pack(">I", crc32(kind + data))


def frame_png(width, height, rotation, raw_pixels):
    # The panel sends big-endian RGB565. Apply its reported rotation using
    # whole pixels without resampling.
    pixels = array("H", raw_pixels)
    if sys.byteorder == "little":
        pixels.byteswap()
    first, across, down = {
        0: (0, 1, width),
        90: (width - 1, width, -1),
        180: (width * height - 1, -1, -width),
        270: (width * (height - 1), -width, 1),
    }[rotation]
    if rotation in {90, 270}:
        width, height = height, width

    scanlines = bytearray(height * (1 + width * 3))
    offset = 0
    for row in range(height):
        offset += 1  # Filter type 0 at the start of each PNG scanline.
        index = first + row * down
        for _ in range(width):
            color = pixels[index]
            scanlines[offset] = CHANNEL_5[color >> 11]
            scanlines[offset + 1] = CHANNEL_6[(color >> 5) & 63]
            scanlines[offset + 2] = CHANNEL_5[color & 31]
            offset += 3
            index += across

    header = pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0)
    return (b"\x89PNG\r\n\x1a\n" + png_chunk(b"IHDR", header)
            + png_chunk(b"IDAT", compress(scanlines)) + png_chunk(b"IEND", b""))


def main():
    parser = ArgumentParser(description=__doc__)
    parser.add_argument("device", help="Local address or URL of the display")
    parser.add_argument("name", help="Filename without .png, such as volume-modal")
    args = parser.parse_args()
    if not (args.name and all(char.isascii() and (char.isalnum() or char in "-_") for char in args.name)):
        parser.error("Use only letters, numbers, hyphens, and underscores in the filename.")

    output = OUTPUT_DIRECTORY / f"{args.name}.png"
    try:
        if output.exists():
            raise FileExistsError
        png = frame_png(*fetch_frame(args.device))
        output.parent.mkdir(exist_ok=True)
        with output.open("xb") as file:
            file.write(png)
    except FileExistsError:
        parser.exit(1, f"{output.name} already exists. Choose a different name.\n")
    except HTTPError as error:
        if error.code in {401, 403}:
            parser.exit(1, "Sign in to the panel dashboard and use Download capture under System → Diagnostics.\n")
        if error.code == 404:
            parser.exit(1, "This firmware has no screen capture. Update the display firmware.\n")
        if error.code == 409:
            parser.exit(1, "Enable Diagnostics in the panel's System tab first.\n")
        if error.code == 503:
            parser.exit(1, "The display could not supply a frame. Wake the screen and try again.\n")
        parser.exit(1, f"The display returned HTTP {error.code}.\n")
    except (OSError, ValueError, HTTPException) as error:
        parser.exit(1, f"Capture failed. {error}\n")
    print(f"Saved {output}")


if __name__ == "__main__":
    main()
