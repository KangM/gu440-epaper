package epaper.image;

import android.content.ContentResolver;
import android.database.Cursor;
import android.graphics.Bitmap;
import android.graphics.BitmapFactory;
import android.graphics.Canvas;
import android.graphics.Matrix;
import android.graphics.Paint;
import android.graphics.Rect;
import android.graphics.RectF;
import android.media.ExifInterface;
import android.net.Uri;
import android.provider.OpenableColumns;

import java.io.DataInputStream;
import java.io.EOFException;
import java.io.IOException;
import java.io.InputStream;
import java.util.Locale;

final class PanelImage {
    static final int WIDTH = PanelQuantizer.WIDTH;
    static final int HEIGHT = PanelQuantizer.HEIGHT;
    private static final int PLANE_BYTES = PanelQuantizer.PLANE_BYTES;
    private static final int SAMPLE_LIMIT = 2048;
    private static final int WHITE = 0xfffaf8f3;
    private static final int BLACK = 0xff191716;
    private static final int RED = 0xffb81d24;
    private PanelImage() {
    }

    static boolean isPackedFile(ContentResolver resolver, Uri uri) {
        String name = uri.getLastPathSegment();
        try (Cursor cursor = resolver.query(uri, new String[]{OpenableColumns.DISPLAY_NAME},
                null, null, null)) {
            if (cursor != null && cursor.moveToFirst()) {
                int index = cursor.getColumnIndex(OpenableColumns.DISPLAY_NAME);
                if (index >= 0 && !cursor.isNull(index)) {
                    name = cursor.getString(index);
                }
            }
        } catch (IllegalArgumentException ignored) {
            // Providers without file-name metadata still expose a URI.
        }
        return name != null && name.toLowerCase(Locale.ROOT).endsWith(".epd");
    }

    static byte[] readPackedFile(ContentResolver resolver, Uri uri) throws IOException {
        byte[] image = new byte[2 * PLANE_BYTES];
        try (InputStream stream = resolver.openInputStream(uri)) {
            if (stream == null) {
                throw new IOException("无法打开 EPD 文件。");
            }
            DataInputStream data = new DataInputStream(stream);
            data.readFully(image);
            if (data.read() != -1) {
                throw new IOException("EPD 图像必须为 5512 字节。");
            }
        } catch (EOFException incomplete) {
            throw new IOException("EPD 图像必须为 5512 字节。", incomplete);
        }
        validate(image);
        return image;
    }

    static Bitmap decode(ContentResolver resolver, Uri uri) throws IOException {
        BitmapFactory.Options options = new BitmapFactory.Options();
        options.inJustDecodeBounds = true;
        try (InputStream input = resolver.openInputStream(uri)) {
            BitmapFactory.decodeStream(input, null, options);
        }
        if (options.outWidth <= 0 || options.outHeight <= 0) {
            throw new IOException("无法识别图片格式。");
        }
        options.inSampleSize = 1;
        int dimension = Math.max(options.outWidth, options.outHeight);
        while (dimension / options.inSampleSize > SAMPLE_LIMIT) {
            options.inSampleSize *= 2;
        }
        options.inJustDecodeBounds = false;
        options.inPreferredConfig = Bitmap.Config.ARGB_8888;
        Bitmap bitmap;
        try (InputStream input = resolver.openInputStream(uri)) {
            bitmap = BitmapFactory.decodeStream(input, null, options);
        }
        if (bitmap == null) {
            throw new IOException("无法解码这张图片。");
        }
        int orientation = ExifInterface.ORIENTATION_NORMAL;
        try (InputStream input = resolver.openInputStream(uri)) {
            if (input != null) {
                orientation = new ExifInterface(input).getAttributeInt(
                        ExifInterface.TAG_ORIENTATION, orientation);
            }
        } catch (IOException ignored) {
            // Several decodable formats have no EXIF orientation.
        }
        Bitmap upright = orient(bitmap, orientation);
        Rect source = opaqueBounds(upright);
        return Bitmap.createBitmap(upright, source.left, source.top, source.width(), source.height());
    }

    private static Bitmap orient(Bitmap bitmap, int orientation) {
        Matrix transform = new Matrix();
        switch (orientation) {
            case ExifInterface.ORIENTATION_FLIP_HORIZONTAL:
                transform.setScale(-1, 1);
                break;
            case ExifInterface.ORIENTATION_ROTATE_180:
                transform.setRotate(180);
                break;
            case ExifInterface.ORIENTATION_FLIP_VERTICAL:
                transform.setScale(1, -1);
                break;
            case ExifInterface.ORIENTATION_TRANSPOSE:
                transform.setRotate(90);
                transform.postScale(-1, 1);
                break;
            case ExifInterface.ORIENTATION_ROTATE_90:
                transform.setRotate(90);
                break;
            case ExifInterface.ORIENTATION_TRANSVERSE:
                transform.setRotate(-90);
                transform.postScale(-1, 1);
                break;
            case ExifInterface.ORIENTATION_ROTATE_270:
                transform.setRotate(-90);
                break;
            default:
                return bitmap;
        }
        return Bitmap.createBitmap(bitmap, 0, 0, bitmap.getWidth(), bitmap.getHeight(),
                transform, true);
    }

    private static Rect opaqueBounds(Bitmap bitmap) throws IOException {
        int width = bitmap.getWidth();
        int height = bitmap.getHeight();
        int left = width, top = height, right = 0, bottom = 0;
        int[] row = new int[width];
        for (int y = 0; y < height; ++y) {
            bitmap.getPixels(row, 0, width, 0, y, width, 1);
            for (int x = 0; x < width; ++x) {
                if (alpha(row[x]) != 0) {
                    left = Math.min(left, x);
                    right = Math.max(right, x + 1);
                    top = Math.min(top, y);
                    bottom = y + 1;
                }
            }
        }
        if (left >= right || top >= bottom) {
            throw new IOException("图片完全透明。");
        }
        return new Rect(left, top, right, bottom);
    }

    static float fitScale(Bitmap source) {
        return Math.min((WIDTH - 4f) / source.getWidth(), (HEIGHT - 6f) / source.getHeight());
    }

    static byte[] encodeCrop(Bitmap source, float zoom, float offsetX, float offsetY,
                             float angle, PanelQuantizer.Settings settings) {
        float scale = fitScale(source) * zoom;
        float width = source.getWidth() * scale;
        float height = source.getHeight() * scale;
        float centerX = WIDTH * 0.5f + offsetX;
        float centerY = HEIGHT * 0.5f + offsetY;
        RectF destination = new RectF(centerX - width * 0.5f, centerY - height * 0.5f,
                centerX + width * 0.5f, centerY + height * 0.5f);
        Bitmap frame = Bitmap.createBitmap(WIDTH, HEIGHT, Bitmap.Config.ARGB_8888);
        Canvas canvas = new Canvas(frame);
        if (angle != 0f) {
            canvas.rotate(angle, centerX, centerY);
        }
        canvas.drawBitmap(source, null, destination, new Paint(Paint.FILTER_BITMAP_FLAG));
        int[] samples = new int[WIDTH * HEIGHT];
        frame.getPixels(samples, 0, WIDTH, 0, 0, WIDTH, HEIGHT);
        frame.recycle();
        return PanelQuantizer.pack(samples, settings);
    }

    private static void validate(byte[] image) {
        if (image.length != 2 * PLANE_BYTES) {
            throw new IllegalArgumentException("图像数据长度不正确。");
        }
        for (int i = 0; i < PLANE_BYTES; ++i) {
            if ((image[i] & image[i + PLANE_BYTES]) != 0) {
                throw new IllegalArgumentException("图像包含重叠的红黑像素。");
            }
        }
    }

    static Bitmap preview(byte[] image) {
        return toBitmap(image, WHITE, BLACK, RED);
    }

    static Bitmap editableBitmap(byte[] image) {
        return toBitmap(image, 0xffffffff, 0xff000000, 0xffff0000);
    }

    private static Bitmap toBitmap(byte[] image, int white, int black, int red) {
        validate(image);
        int[] pixels = new int[WIDTH * HEIGHT];
        for (int i = 0; i < pixels.length; ++i) {
            int index = i / 8;
            int bit = 0x80 >>> (i & 7);
            pixels[i] = (image[index] & bit) != 0 ? black :
                    (image[index + PLANE_BYTES] & bit) != 0 ? red : white;
        }
        return Bitmap.createBitmap(pixels, WIDTH, HEIGHT, Bitmap.Config.ARGB_8888);
    }

    private static int alpha(int pixel) {
        return pixel >>> 24;
    }
}
