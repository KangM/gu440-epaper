package epaper.image;

import android.app.Activity;
import android.app.AlertDialog;
import android.content.Context;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.RectF;
import android.view.Gravity;
import android.view.MotionEvent;
import android.view.ScaleGestureDetector;
import android.view.View;
import android.widget.AdapterView;
import android.widget.ArrayAdapter;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.SeekBar;
import android.widget.Spinner;
import android.widget.TextView;

import java.util.Locale;

final class ImageEditor {
    private static final int WIDTH = PanelImage.WIDTH;
    private static final int HEIGHT = PanelImage.HEIGHT;
    private static final int ZOOM_STEPS = 500;
    private static final int ANGLE_STEPS = 720;
    private static final float MIN_ZOOM = 0.2f;
    private static final float SNAP_DEGREES = 1.5f;
    private static final int HOLD_STEPS = 490;
    private static final int HOLD_MS_MAX = 24500;
    private static final float[] SNAP_TARGETS = {-180f, -90f, 0f, 90f, 180f};

    static final class Framing {
        float zoom = 1;
        float x;
        float y;
        float angle;
        PanelQuantizer.Settings settings = new PanelQuantizer.Settings();
        /* Write-time setting, not part of the packed image: 0 refreshes fully,
           anything else stops the waveform early to leave a grey. */
        int holdMs;

        Framing() {
        }

        Framing(Framing previous) {
            if (previous != null) {
                zoom = previous.zoom;
                x = previous.x;
                y = previous.y;
                angle = previous.angle;
                settings = new PanelQuantizer.Settings(previous.settings);
                holdMs = previous.holdMs;
            }
        }
    }

    interface Applied {
        void use(Framing framing, byte[] image);
    }

    private final Activity activity;
    private final Bitmap source;
    private final Framing framing;
    private final float fillZoom;
    private final float maxZoom;
    private CropPreview preview;
    private SeekBar zoomBar;
    private TextView zoomLabel;
    private SeekBar angleBar;
    private TextView angleLabel;
    private LinearLayout ditherRow;
    private LinearLayout thresholdRow;
    private LinearLayout redRow;
    private TextView thresholdLabel;
    private TextView redLabel;
    private TextView holdLabel;

    ImageEditor(Activity activity, Bitmap source, Framing initial) {
        this.activity = activity;
        this.source = source;
        framing = new Framing(initial);
        float fillScale = Math.max((float) WIDTH / source.getWidth(),
                (float) HEIGHT / source.getHeight());
        fillZoom = fillScale / PanelImage.fitScale(source);
        maxZoom = Math.max(8, 2 * fillZoom);
    }

    AlertDialog show(Applied apply, Runnable dismissed) {
        ScrollView scroll = new ScrollView(activity);
        LinearLayout content = new LinearLayout(activity);
        content.setOrientation(LinearLayout.VERTICAL);
        content.setPadding(dp(18), dp(6), dp(18), dp(4));
        scroll.addView(content);

        preview = new CropPreview(activity);
        int screen = activity.getResources().getConfiguration().screenHeightDp;
        int height = Math.max(200, Math.min(350, screen - 270));
        content.addView(preview, new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, dp(height)));

        TextView gestures = new TextView(activity);
        gestures.setText("拖动裁切 · 双指缩放 · 双指旋转");
        gestures.setGravity(Gravity.CENTER);
        content.addView(gestures);

        LinearLayout zoomRow = new LinearLayout(activity);
        zoomRow.setGravity(Gravity.CENTER_VERTICAL);
        zoomBar = new SeekBar(activity);
        zoomBar.setMax(ZOOM_STEPS);
        zoomBar.setContentDescription("缩放比例");
        zoomRow.addView(zoomBar, new LinearLayout.LayoutParams(0, dp(45), 1));
        zoomLabel = new TextView(activity);
        zoomLabel.setGravity(Gravity.END);
        zoomLabel.setMinWidth(dp(60));
        zoomRow.addView(zoomLabel);
        content.addView(zoomRow);
        syncZoom();
        zoomBar.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
            @Override
            public void onProgressChanged(SeekBar bar, int value, boolean fromUser) {
                if (fromUser) {
                    scaleTo((float) (MIN_ZOOM * Math.pow(maxZoom / MIN_ZOOM,
                            (double) value / ZOOM_STEPS)), 0, 0, 0, 0);
                }
            }

            @Override public void onStartTrackingTouch(SeekBar bar) {
            }

            @Override public void onStopTrackingTouch(SeekBar bar) {
            }
        });

        LinearLayout framingRow = new LinearLayout(activity);
        addButton(framingRow, "适应", () -> center(1));
        addButton(framingRow, "铺满", () -> center(fillZoom));
        content.addView(framingRow);

        LinearLayout angleRow = new LinearLayout(activity);
        angleRow.setGravity(Gravity.CENTER_VERTICAL);
        angleBar = new SeekBar(activity);
        angleBar.setMax(ANGLE_STEPS);
        angleBar.setContentDescription("旋转角度");
        angleRow.addView(angleBar, new LinearLayout.LayoutParams(0, dp(45), 1));
        angleLabel = new TextView(activity);
        angleLabel.setGravity(Gravity.END);
        angleLabel.setMinWidth(dp(60));
        angleRow.addView(angleLabel);
        content.addView(angleRow);
        syncAngle();
        angleBar.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
            @Override
            public void onProgressChanged(SeekBar bar, int value, boolean fromUser) {
                if (fromUser) {
                    snapTo(angleOf(value));
                }
            }

            @Override public void onStartTrackingTouch(SeekBar bar) {
            }

            @Override public void onStopTrackingTouch(SeekBar bar) {
            }
        });

        LinearLayout turnRow = new LinearLayout(activity);
        addButton(turnRow, "−90°", () -> snapTo(framing.angle - 90f));
        addButton(turnRow, "0°", () -> snapTo(0f));
        addButton(turnRow, "+90°", () -> snapTo(framing.angle + 90f));
        addButton(turnRow, "180°", () -> snapTo(180f));
        content.addView(turnRow);

        PanelQuantizer.Mode[] modes = PanelQuantizer.Mode.values();
        String[] modeLabels = new String[modes.length];
        for (int i = 0; i < modes.length; ++i) {
            modeLabels[i] = modes[i].label;
        }
        Spinner palette = spinner(modeLabels, framing.settings.mode.ordinal());
        palette.setContentDescription("图像颜色模式");
        palette.setOnItemSelectedListener(new AdapterView.OnItemSelectedListener() {
            @Override
            public void onItemSelected(AdapterView<?> parent, View view, int position, long id) {
                framing.settings.mode = modes[position];
                syncColorControls();
            }

            @Override public void onNothingSelected(AdapterView<?> parent) {
            }
        });
        content.addView(palette, new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, dp(45)));

        PanelQuantizer.Dither[] dithers = PanelQuantizer.Dither.values();
        String[] ditherLabels = new String[dithers.length];
        for (int i = 0; i < dithers.length; ++i) {
            ditherLabels[i] = dithers[i].label;
        }
        Spinner grain = spinner(ditherLabels, framing.settings.dither.ordinal());
        grain.setContentDescription("灰度网点算法");
        grain.setOnItemSelectedListener(new AdapterView.OnItemSelectedListener() {
            @Override
            public void onItemSelected(AdapterView<?> parent, View view, int position, long id) {
                framing.settings.dither = dithers[position];
                preview.update();
            }

            @Override public void onNothingSelected(AdapterView<?> parent) {
            }
        });
        ditherRow = new LinearLayout(activity);
        ditherRow.addView(grain, new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, dp(45)));
        content.addView(ditherRow);

        thresholdRow = new LinearLayout(activity);
        thresholdRow.setGravity(Gravity.CENTER_VERTICAL);
        TextView thresholdTitle = new TextView(activity);
        thresholdTitle.setText("阈值");
        thresholdRow.addView(thresholdTitle, new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.WRAP_CONTENT, LinearLayout.LayoutParams.WRAP_CONTENT));
        SeekBar thresholdBar = new SeekBar(activity);
        thresholdBar.setMax(100);
        thresholdBar.setProgress(framing.settings.threshold);
        thresholdBar.setContentDescription("黑白阈值，越大越黑");
        thresholdRow.addView(thresholdBar, new LinearLayout.LayoutParams(0, dp(45), 1));
        thresholdLabel = new TextView(activity);
        thresholdLabel.setGravity(Gravity.END);
        thresholdLabel.setMinWidth(dp(56));
        thresholdRow.addView(thresholdLabel);
        content.addView(thresholdRow);
        syncThreshold();
        thresholdBar.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
            @Override
            public void onProgressChanged(SeekBar bar, int value, boolean fromUser) {
                if (fromUser) {
                    framing.settings.threshold = value;
                    syncThreshold();
                    preview.update();
                }
            }

            @Override public void onStartTrackingTouch(SeekBar bar) {
            }

            @Override public void onStopTrackingTouch(SeekBar bar) {
            }
        });

        redRow = new LinearLayout(activity);
        redRow.setGravity(Gravity.CENTER_VERTICAL);
        TextView redTitle = new TextView(activity);
        redTitle.setText("红色");
        redRow.addView(redTitle, new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.WRAP_CONTENT, LinearLayout.LayoutParams.WRAP_CONTENT));
        SeekBar redBar = new SeekBar(activity);
        redBar.setMax(100);
        redBar.setProgress(framing.settings.red);
        redBar.setContentDescription("红色灵敏度，越大红色区域越多");
        redRow.addView(redBar, new LinearLayout.LayoutParams(0, dp(45), 1));
        redLabel = new TextView(activity);
        redLabel.setGravity(Gravity.END);
        redLabel.setMinWidth(dp(56));
        redRow.addView(redLabel);
        content.addView(redRow);
        syncRed();
        redBar.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
            @Override
            public void onProgressChanged(SeekBar bar, int value, boolean fromUser) {
                if (fromUser) {
                    framing.settings.red = value;
                    syncRed();
                    preview.update();
                }
            }

            @Override public void onStartTrackingTouch(SeekBar bar) {
            }

            @Override public void onStopTrackingTouch(SeekBar bar) {
            }
        });
        syncColorControls();

        LinearLayout holdRow = new LinearLayout(activity);
        holdRow.setGravity(Gravity.CENTER_VERTICAL);
        TextView holdTitle = new TextView(activity);
        holdTitle.setText("墨色");
        holdRow.addView(holdTitle, new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.WRAP_CONTENT, LinearLayout.LayoutParams.WRAP_CONTENT));
        SeekBar holdBar = new SeekBar(activity);
        holdBar.setMax(HOLD_STEPS);
        holdBar.setProgress(Math.round(framing.holdMs / (float) HOLD_MS_MAX * HOLD_STEPS));
        holdBar.setContentDescription("写入时提前断电的时刻，越小越浅");
        holdRow.addView(holdBar, new LinearLayout.LayoutParams(0, dp(45), 1));
        holdLabel = new TextView(activity);
        holdLabel.setGravity(Gravity.END);
        holdLabel.setMinWidth(dp(60));
        holdRow.addView(holdLabel);
        content.addView(holdRow);
        syncHold();
        holdBar.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
            @Override
            public void onProgressChanged(SeekBar bar, int value, boolean fromUser) {
                if (fromUser) {
                    framing.holdMs = Math.round(value * (float) HOLD_MS_MAX / HOLD_STEPS / 50) * 50;
                    syncHold();
                }
            }

            @Override public void onStartTrackingTouch(SeekBar bar) {
            }

            @Override public void onStopTrackingTouch(SeekBar bar) {
            }
        });

        AlertDialog dialog = new AlertDialog.Builder(activity)
                .setTitle("裁切和颜色")
                .setView(scroll)
                .setPositiveButton("应用", (ignored, which) ->
                        apply.use(new Framing(framing), encode()))
                .setNegativeButton("取消", null)
                .create();
        dialog.setOnDismissListener(ignored -> dismissed.run());
        dialog.show();
        return dialog;
    }

    private byte[] encode() {
        return PanelImage.encodeCrop(source, framing.zoom, framing.x, framing.y,
                framing.angle, framing.settings);
    }

    private Spinner spinner(String[] labels, int selection) {
        Spinner view = new Spinner(activity, Spinner.MODE_DROPDOWN);
        ArrayAdapter<String> choices = new ArrayAdapter<>(activity,
                android.R.layout.simple_spinner_item, labels);
        choices.setDropDownViewResource(android.R.layout.simple_spinner_dropdown_item);
        view.setAdapter(choices);
        view.setSelection(selection);
        return view;
    }

    private void syncColorControls() {
        if (ditherRow == null || thresholdRow == null || redRow == null) {
            return;
        }
        boolean dither = framing.settings.mode.dither;
        ditherRow.setVisibility(dither ? View.VISIBLE : View.GONE);
        thresholdRow.setVisibility(dither ? View.VISIBLE : View.GONE);
        redRow.setVisibility(dither && framing.settings.mode.red ? View.VISIBLE : View.GONE);
        preview.update();
    }

    private void syncThreshold() {
        thresholdLabel.setText(String.format(Locale.ROOT, "%d",
                128 + framing.settings.bias()));
    }

    private void syncRed() {
        redLabel.setText(String.format(Locale.ROOT, "%d", framing.settings.red));
    }

    private void syncHold() {
        holdLabel.setText(framing.holdMs == 0
                ? "全刷" : String.format(Locale.ROOT, "%.1fs", framing.holdMs / 1000f));
    }

    private void addButton(LinearLayout row, String label, Runnable action) {
        Button button = new Button(activity);
        button.setText(label);
        button.setAllCaps(false);
        button.setOnClickListener(view -> action.run());
        row.addView(button, new LinearLayout.LayoutParams(0, dp(46), 1));
    }

    private void center(float zoom) {
        framing.zoom = zoom;
        framing.x = 0;
        framing.y = 0;
        syncZoom();
        preview.update();
    }

    private static float normalizeAngle(float angle) {
        float wrapped = angle % 360f;
        if (wrapped > 180f) {
            wrapped -= 360f;
        } else if (wrapped <= -180f) {
            wrapped += 360f;
        }
        return wrapped;
    }

    private static float angleOf(int progress) {
        return (progress - ANGLE_STEPS * 0.5f) * (180f / (ANGLE_STEPS * 0.5f));
    }

    private static int progressOf(float angle) {
        return Math.round(angle * (ANGLE_STEPS * 0.5f) / 180f + ANGLE_STEPS * 0.5f);
    }

    /* Buttons and the slider latch onto the quarter turns; the two-finger
       gesture does not, so a hand-held twist is never pulled away. */
    private void snapTo(float angle) {
        float value = normalizeAngle(angle);
        for (float target : SNAP_TARGETS) {
            if (Math.abs(value - target) <= SNAP_DEGREES) {
                value = target;
                break;
            }
        }
        rotateTo(value);
    }

    private void rotateTo(float angle) {
        framing.angle = normalizeAngle(angle);
        syncAngle();
        preview.update();
    }

    private void syncAngle() {
        angleBar.setProgress(progressOf(framing.angle));
        angleLabel.setText(String.format(Locale.ROOT, "%d°", Math.round(framing.angle)));
    }

    private void scaleTo(float zoom, float oldX, float oldY, float newX, float newY) {
        float updated = Math.max(MIN_ZOOM, Math.min(maxZoom, zoom));
        float ratio = updated / framing.zoom;
        framing.x = newX + (framing.x - oldX) * ratio;
        framing.y = newY + (framing.y - oldY) * ratio;
        framing.zoom = updated;
        syncZoom();
        preview.update();
    }

    private void syncZoom() {
        double units = Math.log(framing.zoom / MIN_ZOOM) / Math.log(maxZoom / MIN_ZOOM);
        zoomBar.setProgress((int) Math.round(units * ZOOM_STEPS));
        zoomLabel.setText(String.format(Locale.ROOT, "%d%%", Math.round(framing.zoom * 100)));
    }

    private int dp(float value) {
        return Math.round(value * activity.getResources().getDisplayMetrics().density);
    }

    private final class CropPreview extends View {
        private final RectF window = new RectF();
        private final Paint fill = new Paint();
        private final Paint border = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final ScaleGestureDetector pinch;
        private Bitmap pixels;
        private boolean dirty = true;
        private boolean dragged;
        private float lastX;
        private float lastY;
        private float lastTwist;

        CropPreview(Context context) {
            super(context);
            setContentDescription("104 乘 212 像素裁切预览");
            border.setColor(0xffa69a96);
            border.setStyle(Paint.Style.STROKE);
            border.setStrokeWidth(dp(1));
            pinch = new ScaleGestureDetector(context, new ScaleGestureDetector.SimpleOnScaleGestureListener() {
                private float anchorX;
                private float anchorY;

                @Override
                public boolean onScaleBegin(ScaleGestureDetector detector) {
                    anchorX = panelX(detector.getFocusX());
                    anchorY = panelY(detector.getFocusY());
                    return true;
                }

                @Override
                public boolean onScale(ScaleGestureDetector detector) {
                    float x = panelX(detector.getFocusX());
                    float y = panelY(detector.getFocusY());
                    scaleTo(framing.zoom * detector.getScaleFactor(), anchorX, anchorY, x, y);
                    anchorX = x;
                    anchorY = y;
                    dragged = true;
                    return true;
                }
            });
            pinch.setQuickScaleEnabled(false);
        }

        void update() {
            dirty = true;
            postInvalidateOnAnimation();
        }

        @Override
        protected void onSizeChanged(int width, int height, int oldWidth, int oldHeight) {
            float inset = dp(3);
            float scale = Math.min((width - 2 * inset) / WIDTH, (height - 2 * inset) / HEIGHT);
            float halfWidth = WIDTH * scale * 0.5f;
            float halfHeight = HEIGHT * scale * 0.5f;
            window.set(width * 0.5f - halfWidth, height * 0.5f - halfHeight,
                    width * 0.5f + halfWidth, height * 0.5f + halfHeight);
        }

        @Override
        protected void onDraw(Canvas canvas) {
            super.onDraw(canvas);
            if (dirty) {
                pixels = PanelImage.preview(encode());
                dirty = false;
            }
            canvas.drawColor(0xfff4ede8);
            canvas.drawBitmap(pixels, null, window, fill);
            canvas.drawRect(window, border);
        }

        private float panelX(float viewX) {
            return (viewX - window.centerX()) * WIDTH / window.width();
        }

        private float panelY(float viewY) {
            return (viewY - window.centerY()) * HEIGHT / window.height();
        }

        private float twistOf(MotionEvent event) {
            double dx = event.getX(1) - event.getX(0);
            double dy = event.getY(1) - event.getY(0);
            return (float) Math.toDegrees(Math.atan2(dy, dx));
        }

        private float spanOf(MotionEvent event) {
            double dx = event.getX(1) - event.getX(0);
            double dy = event.getY(1) - event.getY(0);
            return (float) Math.hypot(dx, dy);
        }

        @Override
        public boolean onTouchEvent(MotionEvent event) {
            int action = event.getActionMasked();
            if (action == MotionEvent.ACTION_DOWN) {
                if (!window.contains(event.getX(), event.getY())) {
                    return false;
                }
                getParent().requestDisallowInterceptTouchEvent(true);
                lastX = event.getX();
                lastY = event.getY();
                dragged = false;
            }
            pinch.onTouchEvent(event);
            if (action == MotionEvent.ACTION_POINTER_DOWN && event.getPointerCount() == 2) {
                lastTwist = twistOf(event);
            }
            if (action == MotionEvent.ACTION_MOVE && event.getPointerCount() >= 2) {
                if (spanOf(event) >= dp(40)) {
                    float twist = twistOf(event);
                    rotateTo(framing.angle + normalizeAngle(twist - lastTwist));
                    lastTwist = twist;
                    dragged = true;
                }
            } else if (action == MotionEvent.ACTION_MOVE && event.getPointerCount() == 1) {
                float x = event.getX();
                float y = event.getY();
                framing.x += panelX(x) - panelX(lastX);
                framing.y += panelY(y) - panelY(lastY);
                lastX = x;
                lastY = y;
                dragged = true;
                update();
            } else if (action == MotionEvent.ACTION_POINTER_UP) {
                int remaining = event.getActionIndex() == 0 ? 1 : 0;
                lastX = event.getX(remaining);
                lastY = event.getY(remaining);
            } else if (action == MotionEvent.ACTION_UP || action == MotionEvent.ACTION_CANCEL) {
                getParent().requestDisallowInterceptTouchEvent(false);
                if (!dragged && action == MotionEvent.ACTION_UP) {
                    performClick();
                }
            }
            return true;
        }

        @Override
        public boolean performClick() {
            return super.performClick();
        }
    }
}
