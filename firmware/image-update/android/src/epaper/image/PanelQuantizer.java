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

    /* 4×4 和 8×8 的 Bayer 掩码，值域 0..n²-1。掩码越大网点越细，
       灰阶越平滑，但小字和小图标越容易被切碎。 */
    private static final int[] MASK_BAYER4 = {
            0, 8, 2, 10,
            12, 4, 14, 6,
            3, 11, 1, 9,
            15, 7, 13, 5,
    };
    private static final int[] MASK_BAYER8 = {
            0, 32, 8, 40, 2, 34, 10, 42,
            48, 16, 56, 24, 50, 18, 58, 26,
            12, 44, 4, 36, 14, 46, 6, 38,
            60, 28, 52, 20, 62, 30, 54, 22,
            3, 35, 11, 43, 1, 33, 9, 41,
            51, 19, 59, 27, 49, 17, 57, 25,
            15, 47, 7, 39, 13, 45, 5, 37,
            63, 31, 55, 23, 61, 29, 53, 21,
    };

    /** 黑白二值化的网点形态。 */
    enum Dither {
        THRESHOLD("硬阈值（无抖动）", null, 0),
        BAYER4("有序 4×4", null, 0),
        BAYER8("有序 8×8", null, 0),
        /* 误差扩散核：{dx, dy, 权重}，dy 取 0..2。分母见下表。 */
        FLOYD("Floyd–Steinberg", new int[][]{
                {1, 0, 7}, {-1, 1, 3}, {0, 1, 5}, {1, 1, 1}}, 16),
        /* Atkinson 只扩散 6/8 的误差，剩下的丢掉，因此高光和暗部更干净，
           中间调对比更硬，接近印刷网点的观感。 */
        ATKINSON("Atkinson", new int[][]{
                {1, 0, 1}, {2, 0, 1}, {-1, 1, 1}, {0, 1, 1}, {1, 1, 1}, {0, 2, 1}}, 8),
        /* Sierra Lite 的核比 Floyd 小，噪点更细，耗时也更低。 */
        SIERRA("Sierra Lite", new int[][]{
                {1, 0, 2}, {-1, 1, 1}, {0, 1, 1}}, 4);

        final String label;
        final int[][] kernel;
        final int denominator;

        Dither(String label, int[][] kernel, int denominator) {
            this.label = label;
            this.kernel = kernel;
            this.denominator = denominator;
        }

        boolean spreadsError() {
            return kernel != null;
        }

        int[] mask() {
            return this == BAYER4 ? MASK_BAYER4 : this == BAYER8 ? MASK_BAYER8 : null;
        }

        int maskSize() {
            return this == BAYER4 ? 4 : this == BAYER8 ? 8 : 0;
        }
    }

    /** 一次编码用到的全部可调参数。 */
    static final class Settings {
        Mode mode = Mode.GRAY_RED;
        Dither dither = Dither.FLOYD;
        /** 0 最浅，50 对应原来的 128，100 最深。 */
        int threshold = 50;
        /** 0 只认正红，50 为出厂判定，100 连砖红和橙色都算红。 */
        int red = 50;

        Settings() {
        }

        Settings(Settings other) {
            if (other != null) {
                mode = other.mode;
                dither = other.dither;
                threshold = other.threshold;
                red = other.red;
            }
        }

        /** 把滑块位置折成亮度偏置：0 → −52，50 → 0，100 → +52。 */
        int bias() {
            return 76 + (threshold * 104 + 50) / 100 - 128;
        }
    }

    private PanelQuantizer() {
    }

    static byte[] pack(int[] pixels, Settings settings) {
        if (pixels.length != WIDTH * HEIGHT) {
            throw new IllegalArgumentException("图像尺寸必须是 104 × 212。");
        }
        Settings active = settings != null ? settings : new Settings();
        Dither dither = active.mode.dither ? active.dither : Dither.THRESHOLD;
        int[] mask = dither.mask();
        int maskSize = dither.maskSize();
        int bias = active.bias();
        byte[] image = new byte[2 * PLANE_BYTES];

        int stride = WIDTH + 4;
        double[] rows = dither.spreadsError() ? new double[3 * stride] : null;
        for (int y = 0; y < HEIGHT; ++y) {
            int step = rows != null && (y & 1) != 0 ? -1 : 1;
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
                int errorIndex = x + 2;
                if (active.mode.red && isRed(r, g, b, active.red)) {
                    setPixel(image, index, PLANE_BYTES);
                    if (rows != null) {
                        /* 红像素吃掉累计误差，否则误差会绕过红色色块，
                           在它另一侧堆出一条黑边。 */
                        rows[errorIndex] = 0;
                    }
                    continue;
                }
                double light = (0.2126 * r + 0.7152 * g + 0.0722 * b) * (alpha / 255.0)
                        + 255 - alpha - bias;
                boolean black;
                if (rows != null) {
                    light += rows[errorIndex];
                    rows[errorIndex] = 0;
                    black = light < 128;
                    double error = (light - (black ? 0 : 255)) / dither.denominator;
                    for (int[] tap : dither.kernel) {
                        rows[tap[1] * stride + errorIndex + tap[0] * step] += tap[2] * error;
                    }
                } else if (mask != null) {
                    int level = mask[(y & (maskSize - 1)) * maskSize + (x & (maskSize - 1))];
                    black = light < (level + 0.5) * 255.0 / (maskSize * maskSize);
                } else {
                    black = light < 128;
                }
                if (black) {
                    setPixel(image, index, 0);
                }
            }
            if (rows != null) {
                System.arraycopy(rows, stride, rows, 0, stride);
                System.arraycopy(rows, 2 * stride, rows, stride, stride);
                java.util.Arrays.fill(rows, 2 * stride, 3 * stride, 0);
            }
        }
        return image;
    }

    /* 只看色相和饱和度，不看绝对亮度。旧判据把门限写成 r 的百分比，
       r 越小门槛越低，于是亮度掉的暖肤色（r≈175, g≈124, b≈99）反而
       通过判定，人脸暗部会整块变红。改成"红是最大通道 + 饱和度够高 +
       色相没偏到橙"之后，正红 (220,30,35) 的 delta/r 是 0.86，同亮度
       的肤色只有 0.43，一刀就能分开。
       sensitivity 越大越松：100 时连砖红、品红都算红，0 时只留正红。 */
    private static boolean isRed(int r, int g, int b, int sensitivity) {
        if (r < g || r < b) {
            return false;
        }
        int delta = r - (g < b ? g : b);
        double k = (sensitivity - 50) / 50.0;
        double saturation = 0.55 - 0.15 * k;
        double warm = 0.30 + 0.15 * k;
        int floor = (int) Math.round(40 - 12 * k);
        return delta >= floor
                && delta >= saturation * r
                && (g - b) <= warm * delta;
    }

    private static void setPixel(byte[] image, int index, int plane) {
        image[plane + index / 8] |= (byte) (0x80 >>> (index & 7));
    }
}
