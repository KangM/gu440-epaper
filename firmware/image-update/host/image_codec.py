"""104 × 212 portrait conversion for the red, black, and white panel."""

from pathlib import Path

from PIL import Image, ImageOps


WIDTH, HEIGHT = 104, 212
PLANE_BYTES = WIDTH * HEIGHT // 8
IMAGE_BYTES = 2 * PLANE_BYTES
COLORS = ((250, 248, 243), (25, 23, 22), (184, 29, 36))
BAYER = ((0, 8, 2, 10), (12, 4, 14, 6), (3, 11, 1, 9), (15, 7, 13, 5))
MODES = ("tricolor", "bw", "grayscale", "red-grayscale")


def validate(data: bytes) -> bytes:
    if len(data) != IMAGE_BYTES:
        raise ValueError(f"图像数据必须为 {IMAGE_BYTES} B。")
    if any(black & red for black, red in zip(data[:PLANE_BYTES], data[PLANE_BYTES:])):
        raise ValueError("红色和黑色平面存在重叠像素。")
    return data


def load_raster(path: Path) -> Image.Image:
    with Image.open(path) as original:
        source = ImageOps.exif_transpose(original).convert("RGBA")
    bounds = source.getchannel("A").getbbox()
    if bounds is None:
        raise ValueError("图片完全透明。")
    return source if bounds == (0, 0, *source.size) else source.crop(bounds)


def scale_raster(source: Image.Image, zoom: float = 1, rotate: bool = False) -> Image.Image:
    """Scale relative to the initial fit, including its small portrait margins."""
    if rotate:
        source = source.transpose(Image.Transpose.ROTATE_180)
    width, height = WIDTH - 4, HEIGHT - 6
    if source.width / source.height > width / height:
        height = source.height / source.width * width
    else:
        width = source.width / source.height * height
    return source.resize((max(1, round(width * zoom)), max(1, round(height * zoom))),
                         Image.Resampling.LANCZOS)


def frame_raster(source: Image.Image, offset_x: float = 0, offset_y: float = 0) -> Image.Image:
    """Place a scaled raster on the physical panel coordinates and clip its edges."""
    canvas = Image.new("RGBA", (WIDTH, HEIGHT))
    canvas.paste(source, ((WIDTH - source.width) // 2 + round(offset_x),
                          (HEIGHT - source.height) // 2 + round(offset_y)))
    return canvas


def rotate_payload(data: bytes) -> bytes:
    validate(data)
    reverse_bits = bytes(int(f"{byte:08b}"[::-1], 2) for byte in range(256))
    return b"".join(data[start:start + PLANE_BYTES][::-1].translate(reverse_bits)
                    for start in (0, PLANE_BYTES))


def is_red(r, g, b):
    redness = r - max(g, b)
    return redness >= 27 and r - g >= 29 and redness > r * 0.24


def convert(path: Path, rotate: bool = False, mode: str | None = None) -> bytes:
    if path.suffix.lower() == ".epd":
        data = validate(path.read_bytes())
        return rotate_payload(data) if rotate else data

    source = load_raster(path)
    canvas = frame_raster(scale_raster(source, rotate=rotate))
    return encode(canvas, mode)


def encode(canvas: Image.Image, mode: str | None = None) -> bytes:
    if canvas.size != (WIDTH, HEIGHT) or canvas.mode != "RGBA":
        raise ValueError("图像必须是 104 × 212 的 RGBA 画布。")
    if mode is None:
        return encode_legacy(canvas)
    if mode not in MODES:
        raise ValueError(f"未知的颜色模式：{mode}")
    return encode_palette(canvas, mode)


def encode_legacy(canvas: Image.Image) -> bytes:
    sample = canvas.load()
    black = bytearray(PLANE_BYTES)
    red = bytearray(PLANE_BYTES)
    for y in range(HEIGHT):
        for x in range(WIDTH):
            r, g, b, alpha = sample[x, y]
            if alpha < 75:
                continue
            threshold = (BAYER[y % 4][x % 4] + 0.5) / 16
            index = y * WIDTH + x
            bit = 0x80 >> (index % 8)
            if is_red(r, g, b):
                plane = red if (r - 38) / 69 > threshold else black
                plane[index // 8] |= bit
                continue
            light = 0.2126 * r + 0.7152 * g + 0.0722 * b
            if b > r + 30 and g > r + 14:
                light -= 24
            light = (light * alpha + 250 * (255 - alpha)) / 255
            if alpha > 135 and light > 151 and 0 < x < WIDTH - 1 and 0 < y < HEIGHT - 1:
                neighbor = min(sample[x + 1, y][3], sample[x - 1, y][3],
                               sample[x, y + 1][3], sample[x, y - 1][3])
                if neighbor < 120:
                    light = min(light, 88 + neighbor * 0.33)
            if (light - 86) / 92 <= threshold:
                black[index // 8] |= bit
    return bytes(black + red)


def encode_palette(canvas: Image.Image, mode: str) -> bytes:
    sample = canvas.load()
    black = bytearray(PLANE_BYTES)
    red = bytearray(PLANE_BYTES)
    use_red = mode in ("tricolor", "red-grayscale")
    dither = mode in ("grayscale", "red-grayscale")
    errors = [0.0] * (WIDTH + 2)
    for y in range(HEIGHT):
        below = [0.0] * (WIDTH + 2)
        direction = -1 if y % 2 and dither else 1
        columns = range(WIDTH) if direction == 1 else range(WIDTH - 1, -1, -1)
        for x in columns:
            r, g, b, alpha = sample[x, y]
            if alpha < 75:
                continue
            pos = y * (WIDTH // 8) + x // 8
            bit = 0x80 >> (x % 8)
            if use_red and is_red(r, g, b):
                red[pos] |= bit
                continue

            light = 0.2126 * r + 0.7152 * g + 0.0722 * b
            light = (light * alpha + 255 * (255 - alpha)) / 255
            index = x + 1
            if dither:
                light = max(0, min(255, light + errors[index]))
            white = light >= 128
            if not white:
                black[pos] |= bit
            if dither:
                error = (light - (255 if white else 0)) / 16
                errors[index + direction] += error * 7
                below[index - direction] += error * 3
                below[index] += error * 5
                below[index + direction] += error
        errors = below
    return bytes(black + red)


def preview(data: bytes, scale: int = 2) -> Image.Image:
    validate(data)
    pixels = []
    for index in range(WIDTH * HEIGHT):
        pos, bit = index // 8, 0x80 >> (index % 8)
        color = 1 if data[pos] & bit else 2 if data[PLANE_BYTES + pos] & bit else 0
        pixels.append(COLORS[color])
    result = Image.new("RGB", (WIDTH, HEIGHT))
    result.putdata(pixels)
    return result.resize((WIDTH * scale, HEIGHT * scale), Image.Resampling.NEAREST)
