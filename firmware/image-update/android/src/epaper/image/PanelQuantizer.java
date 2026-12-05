package epaper.image;

/** Packs 104 × 212 ARGB pixels into the original black and red bit planes. */
final class PanelQuantizer {
    static final int WIDTH = 104;
    static final int HEIGHT = 212;
    static final int PLANE_BYTES = WIDTH * HEIGHT / 8;

    enum Mode {
        TRICOLOR("纯黑白红", true, false),
        BLACK_WHITE("纯黑白", false, false),
        GRAY("灰度（黑白抖动）", false, true),
        GRAY_RED("灰度＋红色", true, true);

        final String label;
        final boolean red;
        final boolean dither;

        Mode(String label, boolean red, boolean dither) {
            this.label = label;
            this.red = red;
            this.dither = dither;
        }
    }

    private PanelQuantizer() {
    }

    static byte[] pack(int[] pixels, Mode mode) {
        if (pixels.length != WIDTH * HEIGHT) {
            throw new IllegalArgumentException("图像尺寸必须是 104 × 212。");
        }
        byte[] image = new byte[2 * PLANE_BYTES];
        double[] rowError = mode.dither ? new double[WIDTH + 2] : null;
        double[] nextError = mode.dither ? new double[WIDTH + 2] : null;
        for (int y = 0; y < HEIGHT; ++y) {
            int step = mode.dither && (y & 1) != 0 ? -1 : 1;
            int x = step > 0 ? 0 : WIDTH - 1;
            for (; x >= 0 && x < WIDTH; x += step) {
                int index = y * WIDTH + x;
                int sample = pixels[index];
                int alpha = sample >>> 24;
                if (alpha < 75) {
                    continue;
                }
                int r = (sample >>> 16) & 0xff;
                int g = (sample >>> 8) & 0xff;
                int b = sample & 0xff;
                int redness = r - Math.max(g, b);
                if (mode.red && redness >= 27 && r - g >= 29 && redness > r * 0.24) {
                    setPixel(image, index, PLANE_BYTES);
                    continue;
                }
                double light = (0.2126 * r + 0.7152 * g + 0.0722 * b) * (alpha / 255.0);
                light += 255 - alpha;
                int errorIndex = x + 1;
                if (mode.dither) {
                    light = Math.max(0, Math.min(255, light + rowError[errorIndex]));
                }
                boolean black = light < 128;
                if (black) {
                    setPixel(image, index, 0);
                }
                if (mode.dither) {
                    double error = (light - (black ? 0 : 255)) / 16.0;
                    rowError[errorIndex + step] += 7 * error;
                    nextError[errorIndex - step] += 3 * error;
                    nextError[errorIndex] += 5 * error;
                    nextError[errorIndex + step] += error;
                }
            }
            if (mode.dither) {
                double[] completed = rowError;
                rowError = nextError;
                nextError = completed;
                java.util.Arrays.fill(nextError, 0);
            }
        }
        return image;
    }

    private static void setPixel(byte[] image, int index, int plane) {
        image[plane + index / 8] |= (byte) (0x80 >>> (index & 7));
    }
}
