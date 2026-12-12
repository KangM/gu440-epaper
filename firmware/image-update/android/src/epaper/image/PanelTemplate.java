package epaper.image;

import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.Typeface;

import java.util.ArrayList;
import java.util.List;

/**
 * 用纯文字拼出 104 × 212 的价签页面。面板只有 1 位黑 + 1 位红，这里只画纯色，
 * 再交给 PanelQuantizer 的 TRICOLOR 硬阈值，文字边缘不会被抖动打碎。
 */
final class PanelTemplate {

    enum Kind {
        TEXT("文字卡片"),
        LIST("待办清单"),
        BOARD("信息牌"),
        NUMBER("大字牌");

        final String label;

        Kind(String label) {
            this.label = label;
        }
    }

    static final int WIDTH = PanelImage.WIDTH;
    static final int HEIGHT = PanelImage.HEIGHT;
    private static final int PAPER = 0xfffaf8f3;
    private static final int INK = 0xff191716;
    private static final int RED = 0xffb81d24;
    private static final int PAD = 5;
    private static final Paint MEASURE = new Paint();

    private PanelTemplate() {
    }

    static byte[] render(Kind kind, String title, String body, String note) {
        String head = clean(title);
        String text = clean(body);
        String foot = clean(note);
        Bitmap page = Bitmap.createBitmap(WIDTH, HEIGHT, Bitmap.Config.ARGB_8888);
        Canvas canvas = new Canvas(page);
        canvas.drawColor(PAPER);
        Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
        paint.setColor(INK);
        paint.setTypeface(Typeface.DEFAULT);
        switch (kind) {
            case LIST:
                drawList(canvas, paint, head, text, foot);
                break;
            case BOARD:
                drawBoard(canvas, paint, head, text, foot);
                break;
            case NUMBER:
                drawNumber(canvas, paint, head, text, foot);
                break;
            default:
                drawText(canvas, paint, head, text, foot);
                break;
        }
        int[] pixels = new int[WIDTH * HEIGHT];
        page.getPixels(pixels, 0, WIDTH, 0, 0, WIDTH, HEIGHT);
        page.recycle();
        PanelQuantizer.Settings settings = new PanelQuantizer.Settings();
        settings.mode = PanelQuantizer.Mode.TRICOLOR;
        return PanelQuantizer.pack(pixels, settings);
    }

    /* 标题 + 分隔线 + 自动折行的正文 + 底部小字。 */
    private static void drawText(Canvas canvas, Paint paint, String title, String body,
                                 String note) {
        int width = WIDTH - 2 * PAD;
        float y = PAD;
        if (!title.isEmpty()) {
            Block block = fit(title, Typeface.DEFAULT_BOLD, width, 2, 40f, 17f, 11f);
            paint.setTypeface(Typeface.DEFAULT_BOLD);
            paint.setColor(INK);
            paint.setTextSize(block.size);
            for (String line : block.lines) {
                y += block.lineHeight;
                canvas.drawText(line, PAD, y - 4f, paint);
            }
            y += 5f;
            paint.setStrokeWidth(1f);
            paint.setColor(RED);
            canvas.drawLine(PAD, y, WIDTH - PAD, y, paint);
        }
        float room = HEIGHT - PAD - (note.isEmpty() ? 0f : 13f) - (y + 4f);
        if (!body.isEmpty() && room > 6f) {
            Block block = fit(body, Typeface.DEFAULT, width, 14, room, 13f, 8f);
            paint.setTypeface(Typeface.DEFAULT);
            paint.setColor(INK);
            paint.setTextSize(block.size);
            float cursor = y + 4f;
            for (String line : block.lines) {
                cursor += block.lineHeight;
                if (cursor - 3f > y + 4f + room) {
                    break;
                }
                canvas.drawText(line, PAD, cursor - 3f, paint);
            }
        }
        drawFooter(canvas, paint, note, RED);
    }

    /* 标题 + 红色短下划线 + 带方框的条目；[x] 开头视为已完成，画红勾。 */
    private static void drawList(Canvas canvas, Paint paint, String title, String body,
                                 String note) {
        int width = WIDTH - 2 * PAD;
        float y = PAD;
        paint.setTypeface(Typeface.DEFAULT_BOLD);
        paint.setColor(INK);
        if (!title.isEmpty()) {
            Block block = fit(title, Typeface.DEFAULT_BOLD, width, 1, 20f, 15f, 10f);
            paint.setTextSize(block.size);
            y += block.lineHeight;
            canvas.drawText(block.lines.get(0), PAD, y - 4f, paint);
            y += 5f;
            paint.setStrokeWidth(2f);
            paint.setColor(RED);
            canvas.drawLine(PAD, y, PAD + 16f, y, paint);
            y += 2f;
        }
        float limit = HEIGHT - PAD - (note.isEmpty() ? 0f : 13f);
        paint.setTypeface(Typeface.DEFAULT);
        int box = 9;
        for (String raw : body.split("\n")) {
            String item = raw.trim();
            if (item.isEmpty()) {
                continue;
            }
            boolean done = done(item);
            String label = mark(item);
            List<String> lines = wrap(label, Typeface.DEFAULT, 11f, width - box - 5);
            float step = Math.max(16f, Math.min(lines.size(), 2) * 12f + 4f);
            if (y + step > limit) {
                break;
            }
            paint.setStyle(Paint.Style.STROKE);
            paint.setStrokeWidth(1f);
            paint.setColor(done ? RED : INK);
            canvas.drawRect(PAD, y + 2f, PAD + box, y + 2f + box, paint);
            if (done) {
                paint.setStrokeWidth(1.6f);
                canvas.drawLine(PAD + 2f, y + 6.5f, PAD + 4f, y + 9f, paint);
                canvas.drawLine(PAD + 4f, y + 9f, PAD + 7.5f, y + 3f, paint);
            }
            paint.setStyle(Paint.Style.FILL);
            paint.setColor(INK);
            paint.setTextSize(11f);
            float cursor = y + 9.5f;
            for (int i = 0; i < lines.size() && i < 2; ++i) {
                canvas.drawText(lines.get(i), PAD + box + 5f, cursor, paint);
                cursor += 12f;
            }
            y += step;
        }
        drawFooter(canvas, paint, note, RED);
    }

    /* 顶部红色通栏 + 中央状态大字 + 若干行说明，适合门牌 / 工位 / 货架。 */
    private static void drawBoard(Canvas canvas, Paint paint, String title, String body,
                                  String note) {
        int width = WIDTH - 2 * PAD;
        float band = 30f;
        paint.setStyle(Paint.Style.FILL);
        paint.setColor(RED);
        canvas.drawRect(0, 0, WIDTH, band, paint);
        String head = title.isEmpty() ? "信息" : title;
        Block headBlock = fit(head, Typeface.DEFAULT_BOLD, WIDTH - 8, 1, 20f, 16f, 9f);
        paint.setTypeface(Typeface.DEFAULT_BOLD);
        paint.setColor(PAPER);
        paint.setTextSize(headBlock.size);
        paint.setTextAlign(Paint.Align.CENTER);
        canvas.drawText(headBlock.lines.get(0), WIDTH / 2f,
                band / 2f + headBlock.size * 0.36f, paint);
        paint.setTextAlign(Paint.Align.LEFT);

        String[] rows = body.isEmpty() ? new String[0] : body.split("\n");
        float y = band + 8f;
        paint.setColor(INK);
        if (rows.length > 0) {
            Block status = fit(rows[0].trim(), Typeface.DEFAULT_BOLD, width, 2, 46f, 19f, 10f);
            paint.setTypeface(Typeface.DEFAULT_BOLD);
            paint.setTextSize(status.size);
            paint.setTextAlign(Paint.Align.CENTER);
            for (String line : status.lines) {
                y += status.lineHeight;
                canvas.drawText(line, WIDTH / 2f, y - 4f, paint);
            }
            paint.setTextAlign(Paint.Align.LEFT);
            y += 3f;
        }
        paint.setTypeface(Typeface.DEFAULT);
        paint.setTextSize(10f);
        paint.setTextAlign(Paint.Align.CENTER);
        float limit = HEIGHT - PAD - (note.isEmpty() ? 0f : 12f);
        for (int i = 1; i < rows.length; ++i) {
            String line = rows[i].trim();
            if (line.isEmpty() || y + 13f > limit) {
                continue;
            }
            y += 13f;
            canvas.drawText(ellipsis(line, width, 10f), WIDTH / 2f, y, paint);
        }
        paint.setTextAlign(Paint.Align.LEFT);
        drawFooter(canvas, paint, note, INK);
    }

    /* 顶部小字 + 分隔线 + 居中巨型文字 + 底部说明。 */
    private static void drawNumber(Canvas canvas, Paint paint, String title, String body,
                                   String note) {
        int width = WIDTH - 2 * PAD;
        paint.setTextAlign(Paint.Align.CENTER);
        if (!title.isEmpty()) {
            paint.setTypeface(Typeface.DEFAULT);
            paint.setTextSize(9f);
            paint.setColor(RED);
            canvas.drawText(ellipsis(title, width, 9f), WIDTH / 2f, PAD + 8f, paint);
        }
        paint.setStrokeWidth(1f);
        paint.setColor(INK);
        canvas.drawLine(PAD, PAD + 13f, WIDTH - PAD, PAD + 13f, paint);

        String[] rows = body.isEmpty() ? new String[0] : body.split("\n");
        String big = rows.length > 0 ? rows[0].trim() : "";
        float centerY = (PAD + 16f + HEIGHT - PAD - (note.isEmpty() ? 0f : 12f)) / 2f;
        if (!big.isEmpty()) {
            Block block = fit(big, Typeface.DEFAULT_BOLD, width, 2, 96f, 44f, 14f);
            paint.setTypeface(Typeface.DEFAULT_BOLD);
            paint.setColor(INK);
            paint.setTextSize(block.size);
            float cursor = centerY - block.lines.size() * block.lineHeight / 2f
                    + block.lineHeight;
            for (String line : block.lines) {
                canvas.drawText(line, WIDTH / 2f, cursor - block.size * 0.28f, paint);
                cursor += block.lineHeight;
            }
        }
        paint.setTypeface(Typeface.DEFAULT);
        paint.setTextSize(9f);
        float y = centerY + 24f;
        for (int i = 1; i < rows.length; ++i) {
            String line = rows[i].trim();
            if (line.isEmpty()) {
                continue;
            }
            canvas.drawText(ellipsis(line, width, 9f), WIDTH / 2f, y, paint);
            y += 11f;
        }
        paint.setTextAlign(Paint.Align.LEFT);
        drawFooter(canvas, paint, note, INK);
    }

    private static void drawFooter(Canvas canvas, Paint paint, String note, int color) {
        if (note.isEmpty()) {
            return;
        }
        paint.setTypeface(Typeface.DEFAULT);
        paint.setTextSize(9f);
        paint.setColor(color);
        paint.setTextAlign(Paint.Align.RIGHT);
        canvas.drawText(ellipsis(note, WIDTH - 2 * PAD, 9f), WIDTH - PAD, HEIGHT - PAD, paint);
        paint.setTextAlign(Paint.Align.LEFT);
    }

    private static final class Block {
        final List<String> lines;
        final float size;
        final float lineHeight;

        Block(List<String> lines, float size) {
            this.lines = lines;
            this.size = size;
            lineHeight = size + 3f;
        }
    }

    /** 从 base 往 min 逐磅缩小，直到行数与总高都不超限。 */
    private static Block fit(String text, Typeface face, int width, int maxLines,
                             float maxHeight, float base, float min) {
        float size = base;
        while (true) {
            List<String> lines = wrap(text, face, size, width);
            if (size <= min || (lines.size() <= maxLines
                    && lines.size() * (size + 3f) <= maxHeight)) {
                return new Block(lines, size);
            }
            size -= 1f;
        }
    }

    /** 按字符折行：中文没有词边界，逐字量宽度最稳。 */
    private static List<String> wrap(String text, Typeface face, float size, int width) {
        MEASURE.setTypeface(face);
        MEASURE.setTextSize(size);
        List<String> out = new ArrayList<>();
        for (String paragraph : text.split("\n", -1)) {
            StringBuilder line = new StringBuilder();
            float used = 0f;
            for (int i = 0; i < paragraph.length(); ++i) {
                char c = paragraph.charAt(i);
                float advance = MEASURE.measureText(String.valueOf(c));
                if (line.length() > 0 && used + advance > width) {
                    out.add(line.toString());
                    line.setLength(0);
                    used = 0f;
                }
                line.append(c);
                used += advance;
            }
            if (line.length() > 0 || out.isEmpty()) {
                out.add(line.toString());
            }
        }
        if (out.isEmpty()) {
            out.add("");
        }
        return out;
    }

    private static String ellipsis(String text, int width, float size) {
        MEASURE.setTypeface(Typeface.DEFAULT);
        MEASURE.setTextSize(size);
        if (MEASURE.measureText(text) <= width) {
            return text;
        }
        String cut = text;
        while (!cut.isEmpty() && MEASURE.measureText(cut + "…") > width) {
            cut = cut.substring(0, cut.length() - 1);
        }
        return cut + "…";
    }

    private static boolean done(String item) {
        return item.startsWith("[x]") || item.startsWith("[X]") || item.startsWith("✓")
                || item.startsWith("√") || item.startsWith("[√]");
    }

    private static String mark(String item) {
        String text = item;
        if (text.startsWith("[x]") || text.startsWith("[X]")) {
            text = text.substring(3);
        } else if (text.startsWith("[")) {
            int end = text.indexOf(']');
            if (end > 0 && end <= 2) {
                text = text.substring(end + 1);
            }
        } else if (text.startsWith("✓") || text.startsWith("√")) {
            text = text.substring(1);
        }
        return text.trim();
    }

    private static String clean(String text) {
        if (text == null) {
            return "";
        }
        return text.replace("\r\n", "\n").replace('\r', '\n').trim();
    }
}
