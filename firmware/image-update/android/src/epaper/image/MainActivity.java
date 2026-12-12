package epaper.image;

import android.app.Activity;
import android.app.AlertDialog;
import android.content.Intent;
import android.graphics.Bitmap;
import android.graphics.Color;
import android.graphics.drawable.BitmapDrawable;
import android.graphics.drawable.GradientDrawable;
import android.net.Uri;
import android.nfc.NfcAdapter;
import android.nfc.NfcManager;
import android.nfc.Tag;
import android.nfc.TagLostException;
import android.nfc.tech.NfcA;
import android.os.Build;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.os.SystemClock;
import android.view.Gravity;
import android.view.View;
import android.view.WindowInsets;
import android.widget.Button;
import android.widget.EditText;
import android.widget.FrameLayout;
import android.widget.ImageView;
import android.widget.LinearLayout;
import android.widget.ProgressBar;
import android.widget.ScrollView;
import android.widget.SeekBar;
import android.widget.Switch;
import android.widget.TextView;

import java.io.IOException;
import java.io.OutputStream;
import java.util.Arrays;
import java.util.Locale;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;

public final class MainActivity extends Activity {
    private static final int PICK_IMAGE = 1;
    private static final int SAVE_IMAGE = 2;
    private static final int TAG_WAIT_MS = 30000;
    private static final int TRANSFER_BUDGET_MS = 200000;
    private static final int ACCENT = 0xff9a1e29;
    private static final int INK = 0xff232124;
    private static final int MUTED = 0xff514747;
    private static final int PAPER = 0xfffbf8f3;

    private final Handler main = new Handler(Looper.getMainLooper());
    private final ExecutorService worker = Executors.newSingleThreadExecutor();
    private NfcAdapter adapter;
    private Tag foregroundTag;
    private int readerGeneration;
    private boolean readerEnabled;
    private Job current;
    private byte[] displayed;
    private byte[] saving;
    private Bitmap preview;
    private Bitmap editorSource;
    private ImageEditor.Framing framing;
    private AlertDialog editDialog;
    private boolean filePending;
    private boolean destroyed;

    private Button pick;
    private Button template;
    private Button edit;
    private Button read;
    private Button write;
    private Button history;
    private Button light;
    private Button save;
    private Button cancel;
    private TextView status;
    private TextView empty;
    private ImageView imageView;
    private ProgressBar progressBar;
    /* Last settings the tag reported, in the IMG_OP_SETTINGS payload layout. */
    private byte[] lightSettings = {
            (byte) (TagImageTransfer.LIGHT_ON | TagImageTransfer.LIGHT_RING
                    | TagImageTransfer.LIGHT_WHITE),
            100, 100, 100, 100, 2, 0, 0};

    private static final class Job {
        final TagImageTransfer transfer;
        final long deadline = SystemClock.elapsedRealtime() + TRANSFER_BUDGET_MS;
        volatile boolean stopped;
        volatile boolean started;
        boolean claimed;
        byte[] tagId;

        Job(TagImageTransfer transfer, byte[] expectedTagId) {
            this.transfer = transfer;
            tagId = expectedTagId == null ? null : expectedTagId.clone();
        }

        boolean active() {
            return !stopped && SystemClock.elapsedRealtime() < deadline;
        }
    }

    @Override
    public void onCreate(Bundle saved) {
        super.onCreate(saved);
        NfcManager manager = getSystemService(NfcManager.class);
        adapter = manager == null ? null : manager.getDefaultAdapter();
        buildLayout();
        if (saved != null) {
            byte[] old = saved.getByteArray("image");
            if (old != null) {
                display(old);
            }
            saving = saved.getByteArray("saveImage");
        }
        setControls();
    }

    private void buildLayout() {
        ScrollView scroll = new ScrollView(this);
        scroll.setFillViewport(true);
        scroll.setBackgroundColor(PAPER);
        LinearLayout content = new LinearLayout(this);
        content.setOrientation(LinearLayout.VERTICAL);
        content.setPadding(dp(22), dp(20), dp(22), dp(18));
        scroll.addView(content);
        setContentView(scroll);

        scroll.setOnApplyWindowInsetsListener((view, insets) -> {
            if (Build.VERSION.SDK_INT >= 30) {
                android.graphics.Insets safe = insets.getInsets(
                        WindowInsets.Type.systemBars() | WindowInsets.Type.displayCutout());
                view.setPadding(safe.left, safe.top, safe.right, safe.bottom);
            } else {
                view.setPadding(insets.getSystemWindowInsetLeft(), insets.getSystemWindowInsetTop(),
                        insets.getSystemWindowInsetRight(), insets.getSystemWindowInsetBottom());
            }
            return insets;
        });
        scroll.requestApplyInsets();

        TextView title = text("价签图片", 30, INK);
        title.setTypeface(android.graphics.Typeface.DEFAULT_BOLD);
        content.addView(title, match());
        TextView subtitle = text("104 × 212", 14, MUTED);
        addSpaced(content, subtitle, 5);

        FrameLayout stage = new FrameLayout(this);
        stage.setBackground(shape(Color.WHITE, 14, 0xffd8cec9));
        int height = Math.max(230, Math.min(364,
                getResources().getConfiguration().screenHeightDp - 386));
        LinearLayout.LayoutParams stageSize = new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, dp(height));
        stageSize.topMargin = dp(18);
        content.addView(stage, stageSize);

        imageView = new ImageView(this);
        imageView.setContentDescription("价签图片预览");
        imageView.setScaleType(ImageView.ScaleType.FIT_CENTER);
        int padding = dp(10);
        imageView.setPadding(padding, padding, padding, padding);
        stage.addView(imageView, new FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.MATCH_PARENT, FrameLayout.LayoutParams.MATCH_PARENT));

        empty = text("选择图片，或从价签读回", 15, MUTED);
        empty.setGravity(Gravity.CENTER);
        stage.addView(empty, new FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.MATCH_PARENT, FrameLayout.LayoutParams.MATCH_PARENT));

        status = text("选择图片后可预览并写入。", 15, INK);
        status.setMinLines(2);
        status.setAccessibilityLiveRegion(View.ACCESSIBILITY_LIVE_REGION_POLITE);
        addSpaced(content, status, 14);

        progressBar = new ProgressBar(this, null, android.R.attr.progressBarStyleHorizontal);
        progressBar.setMax(TagImageTransfer.IMAGE_BYTES);
        progressBar.setProgressTintList(android.content.res.ColorStateList.valueOf(ACCENT));
        progressBar.setVisibility(View.GONE);
        content.addView(progressBar, match());

        LinearLayout actions = new LinearLayout(this);
        pick = button("选择图片", false);
        read = button("读回图片", false);
        rowButton(actions, pick, 0);
        rowButton(actions, read, 10);
        addSpaced(content, actions, 4);

        template = button("文字模板", false);
        addSpaced(content, template, 8);
        edit = button("编辑裁切和颜色", false);
        addSpaced(content, edit, 8);
        write = button("写入价签", true);
        addSpaced(content, write, 10);
        history = button("历史图片", false);
        addSpaced(content, history, 8);
        light = button("灯光设置", false);
        addSpaced(content, light, 8);
        save = button("保存 PNG", false);
        addSpaced(content, save, 8);
        cancel = button("取消", false);
        addSpaced(content, cancel, 8);

        pick.setOnClickListener(view -> pickImage());
        template.setOnClickListener(view -> showTemplateChooser());
        edit.setOnClickListener(view -> {
            if (editorSource != null) {
                openEditor(editorSource, framing);
            } else if (displayed != null) {
                Bitmap source = PanelImage.editableBitmap(displayed);
                ImageEditor.Framing fullFrame = new ImageEditor.Framing();
                fullFrame.zoom = 1 / PanelImage.fitScale(source);
                openEditor(source, fullFrame);
            }
        });
        read.setOnClickListener(view -> beginScan(new TagImageTransfer(null), null));
        write.setOnClickListener(view -> beginScan(
                new TagImageTransfer(displayed, framing == null ? 0 : framing.holdMs), null));
        history.setOnClickListener(view -> beginScan(TagImageTransfer.history(), null));
        light.setOnClickListener(view -> showLightSettings());
        save.setOnClickListener(view -> saveImage());
        cancel.setOnClickListener(view -> endScan(current, "操作已取消。"));
    }

    private void rowButton(LinearLayout row, Button button, int gap) {
        LinearLayout.LayoutParams params = new LinearLayout.LayoutParams(
                0, LinearLayout.LayoutParams.WRAP_CONTENT, 1);
        params.setMarginStart(dp(gap));
        row.addView(button, params);
    }

    private void addSpaced(LinearLayout parent, View view, int gap) {
        LinearLayout.LayoutParams params = match();
        params.topMargin = dp(gap);
        parent.addView(view, params);
    }

    private static LinearLayout.LayoutParams match() {
        return new LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT,
                LinearLayout.LayoutParams.WRAP_CONTENT);
    }

    private TextView text(String value, int size, int color) {
        TextView label = new TextView(this);
        label.setText(value);
        label.setTextSize(size);
        label.setTextColor(color);
        return label;
    }

    private Button button(String value, boolean primary) {
        Button result = new Button(this);
        result.setAllCaps(false);
        result.setText(value);
        result.setTextSize(16);
        result.setMinHeight(dp(48));
        result.setTextColor(ColorState.colors(primary ? Color.WHITE : ACCENT, 0xff817573));
        result.setBackgroundTintList(ColorState.colors(primary ? ACCENT : 0xfff0e5df,
                0xffebe6e3));
        return result;
    }

    private static final class ColorState {
        static android.content.res.ColorStateList colors(int enabled, int disabled) {
            return new android.content.res.ColorStateList(
                    new int[][]{{-android.R.attr.state_enabled}, {}},
                    new int[]{disabled, enabled});
        }
    }

    private GradientDrawable shape(int color, int radius, int stroke) {
        GradientDrawable background = new GradientDrawable();
        background.setColor(color);
        background.setCornerRadius(dp(radius));
        background.setStroke(dp(1), stroke);
        return background;
    }

    private int dp(float value) {
        return Math.round(value * getResources().getDisplayMetrics().density);
    }

    private void setControls() {
        boolean ready = !filePending && current == null;
        pick.setEnabled(ready);
        template.setEnabled(ready);
        edit.setEnabled(ready && displayed != null);
        edit.setVisibility(displayed == null ? View.GONE : View.VISIBLE);
        read.setEnabled(ready && adapter != null);
        write.setEnabled(ready && adapter != null && displayed != null);
        history.setEnabled(ready && adapter != null);
        save.setEnabled(ready && displayed != null);
        save.setVisibility(displayed == null ? View.GONE : View.VISIBLE);
        cancel.setVisibility(current == null ? View.GONE : View.VISIBLE);
        progressBar.setVisibility(current != null && current.transfer.transfersImage()
                ? View.VISIBLE : View.GONE);
        if (adapter == null && current == null && !filePending) {
            status.setText("此手机没有可用的 NFC，可选图并预览。");
        }
    }

    private void display(byte[] data) {
        Bitmap next = PanelImage.preview(data);
        BitmapDrawable drawable = new BitmapDrawable(getResources(), next);
        drawable.setFilterBitmap(false);
        imageView.setImageDrawable(drawable);
        empty.setVisibility(View.GONE);
        displayed = data;
        preview = next;
        editorSource = null;
        framing = null;
        setControls();
    }

    private void showTemplateChooser() {
        PanelTemplate.Kind[] kinds = PanelTemplate.Kind.values();
        String[] labels = new String[kinds.length];
        for (int i = 0; i < kinds.length; ++i) {
            labels[i] = kinds[i].label;
        }
        new AlertDialog.Builder(this)
                .setTitle("文字模板")
                .setItems(labels, (dialog, which) -> showTemplateEditor(kinds[which]))
                .setNegativeButton("取消", null)
                .show();
    }

    private void showTemplateEditor(PanelTemplate.Kind kind) {
        LinearLayout panel = new LinearLayout(this);
        panel.setOrientation(LinearLayout.VERTICAL);
        panel.setPadding(dp(20), dp(10), dp(20), 0);

        EditText title = field(hintTitle(kind));
        EditText body = field(hintBody(kind));
        body.setMinLines(3);
        body.setGravity(Gravity.TOP | Gravity.START);
        EditText note = field("底部小字（可留空）");
        panel.addView(title, match());
        addSpaced(panel, body, 8);
        addSpaced(panel, note, 8);

        new AlertDialog.Builder(this)
                .setTitle(kind.label)
                .setView(panel)
                .setPositiveButton("生成预览", (dialog, which) -> {
                    String head = title.getText().toString();
                    String text = body.getText().toString();
                    String foot = note.getText().toString();
                    status.setText("正在排版…");
                    worker.execute(() -> {
                        byte[] data = PanelTemplate.render(kind, head, text, foot);
                        main.post(() -> {
                            if (destroyed) {
                                return;
                            }
                            display(data);
                            status.setText("模板已生成，可以写入价签。");
                        });
                    });
                })
                .setNegativeButton("取消", null)
                .show();
    }

    private static String hintTitle(PanelTemplate.Kind kind) {
        switch (kind) {
            case NUMBER:
                return "顶部小字（可留空）";
            case BOARD:
                return "红条里的标题";
            default:
                return "标题";
        }
    }

    private static String hintBody(PanelTemplate.Kind kind) {
        switch (kind) {
            case LIST:
                return "每行一条，已完成用 [x] 开头";
            case NUMBER:
                return "第一行放大，其余行做小字说明";
            case BOARD:
                return "第一行是状态大字，其余行做说明";
            default:
                return "正文，可换行";
        }
    }

    private EditText field(String hint) {
        EditText input = new EditText(this);
        input.setHint(hint);
        input.setTextSize(15);
        input.setTextColor(INK);
        input.setHintTextColor(MUTED);
        return input;
    }

    private void pickImage() {
        Intent picker = new Intent(Intent.ACTION_OPEN_DOCUMENT);
        picker.addCategory(Intent.CATEGORY_OPENABLE);
        picker.setType("*/*");
        picker.putExtra(Intent.EXTRA_MIME_TYPES,
                new String[]{"image/*", "application/octet-stream", "application/x-epd"});
        startActivityForResult(picker, PICK_IMAGE);
    }

    private void saveImage() {
        if (preview == null) {
            return;
        }
        saving = displayed;
        Intent create = new Intent(Intent.ACTION_CREATE_DOCUMENT);
        create.addCategory(Intent.CATEGORY_OPENABLE);
        create.setType("image/png");
        create.putExtra(Intent.EXTRA_TITLE, "价签图片.png");
        startActivityForResult(create, SAVE_IMAGE);
    }

    @Override
    protected void onActivityResult(int requestCode, int resultCode, Intent result) {
        super.onActivityResult(requestCode, resultCode, result);
        if (resultCode != RESULT_OK || result == null || result.getData() == null) {
            if (requestCode == SAVE_IMAGE) {
                saving = null;
            }
            return;
        }
        Uri uri = result.getData();
        if (requestCode == PICK_IMAGE) {
            handlePickedImage(uri);
        } else if (requestCode == SAVE_IMAGE && saving != null) {
            byte[] data = saving;
            saving = null;
            handleSavingImage(uri, data);
        }
    }

    private void handlePickedImage(Uri uri) {
        filePending = true;
        status.setText("正在打开图片…");
        setControls();
        worker.execute(() -> {
            try {
                if (PanelImage.isPackedFile(getContentResolver(), uri)) {
                    byte[] data = PanelImage.readPackedFile(getContentResolver(), uri);
                    main.post(() -> finishFile(data, "EPD 图像已打开，可以写入价签。"));
                } else {
                    Bitmap source = PanelImage.decode(getContentResolver(), uri);
                    main.post(() -> {
                        if (!destroyed) {
                            status.setText("调整完成后可预览并写入。");
                            openEditor(source, null);
                        }
                    });
                }
            } catch (IOException | RuntimeException failure) {
                main.post(() -> finishFile(null, message(failure, "图片读取失败。")));
            }
        });
    }

    private void openEditor(Bitmap source, ImageEditor.Framing initial) {
        filePending = true;
        setControls();
        byte[] previous = displayed;
        editDialog = new ImageEditor(this, source, initial).show((adjusted, image) -> {
            display(image);
            editorSource = source;
            framing = adjusted;
            status.setText("104 × 212 预览已就绪，可以写入价签。");
        }, () -> {
            editDialog = null;
            filePending = false;
            if (!destroyed) {
                if (previous == displayed) {
                    status.setText("已取消编辑。");
                }
                setControls();
            }
        });
    }

    private void handleSavingImage(Uri uri, byte[] data) {
        filePending = true;
        status.setText("正在保存 PNG…");
        setControls();
        worker.execute(() -> {
            try (OutputStream output = getContentResolver().openOutputStream(uri)) {
                if (output == null ||
                        !PanelImage.preview(data).compress(Bitmap.CompressFormat.PNG, 100, output)) {
                    throw new IOException("无法保存 PNG。");
                }
                main.post(() -> finishFile(null, "PNG 已保存。"));
            } catch (IOException | RuntimeException failure) {
                main.post(() -> finishFile(null, message(failure, "保存 PNG 失败。")));
            }
        });
    }

    private void finishFile(byte[] data, String text) {
        if (destroyed) {
            return;
        }
        filePending = false;
        if (data != null) {
            display(data);
        }
        status.setText(text);
        setControls();
    }

    private interface Value {
        void set(int value);
    }

    /* Light settings travel in a single IMG_OP_SETTINGS frame: the dialog edits
       a copy of the last known payload and the tag echoes back what it kept. */
    private void showLightSettings() {
        final byte[] s = lightSettings.clone();
        LinearLayout panel = new LinearLayout(this);
        panel.setOrientation(LinearLayout.VERTICAL);
        int padding = dp(20);
        panel.setPadding(padding, dp(8), padding, 0);

        final Switch on = new Switch(this);
        on.setText("灯光开启");
        on.setChecked((s[0] & TagImageTransfer.LIGHT_ON) != 0);
        panel.addView(on, match());

        addSpaced(panel, text("亮度按比例缩放到 RGB 和白灯。", 13, MUTED), 12);
        slider(panel, "亮度 %", s[1] & 0xff, 100, value -> s[1] = (byte) value);

        final Switch ring = new Switch(this);
        ring.setText("彩环轮转");
        ring.setChecked((s[0] & TagImageTransfer.LIGHT_RING) != 0);
        addSpaced(panel, ring, 14);

        addSpaced(panel, text("固定颜色（关闭彩环时生效）", 13, MUTED), 12);
        SeekBar red = slider(panel, "红 %", s[2] & 0xff, 100, value -> s[2] = (byte) value);
        SeekBar green = slider(panel, "绿 %", s[3] & 0xff, 100, value -> s[3] = (byte) value);
        SeekBar blue = slider(panel, "蓝 %", s[4] & 0xff, 100, value -> s[4] = (byte) value);

        final TextView speedLabel = text("一圈  " + lapSeconds(s[5] & 0xff), 14, MUTED);
        addSpaced(panel, speedLabel, 14);
        SeekBar speed = new SeekBar(this);
        speed.setMax(98);
        speed.setProgress(Math.max(0, Math.min(98, (s[5] & 0xff) - 2)));
        speed.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
            @Override
            public void onProgressChanged(SeekBar seek, int progress, boolean fromUser) {
                int period = progress + 2;
                s[5] = (byte) period;
                speedLabel.setText("一圈  " + lapSeconds(period));
            }

            @Override
            public void onStartTrackingTouch(SeekBar seek) {
            }

            @Override
            public void onStopTrackingTouch(SeekBar seek) {
            }
        });
        addSpaced(panel, speed, 2);

        final Switch white = new Switch(this);
        white.setText("白灯指示（窗口双闪与呼吸）");
        white.setChecked((s[0] & TagImageTransfer.LIGHT_WHITE) != 0);
        addSpaced(panel, white, 16);

        View.OnClickListener syncFlags = view -> s[0] = (byte) (
                (on.isChecked() ? TagImageTransfer.LIGHT_ON : 0) |
                (ring.isChecked() ? TagImageTransfer.LIGHT_RING : 0) |
                (white.isChecked() ? TagImageTransfer.LIGHT_WHITE : 0));
        on.setOnClickListener(syncFlags);
        ring.setOnClickListener(syncFlags);
        white.setOnClickListener(syncFlags);

        final SeekBar[] fixed = {red, green, blue};
        Runnable syncColours = () -> {
            boolean enabled = !ring.isChecked();
            for (SeekBar bar : fixed) {
                bar.setEnabled(enabled);
            }
        };
        ring.setOnCheckedChangeListener((button, checked) -> syncColours.run());
        syncColours.run();

        ScrollView scroll = new ScrollView(this);
        scroll.addView(panel);
        new AlertDialog.Builder(this)
                .setTitle("灯光设置")
                .setView(scroll)
                .setPositiveButton("写入价签", (dialog, which) ->
                        beginScan(TagImageTransfer.settings(s), null))
                .setNeutralButton("读回", (dialog, which) ->
                        beginScan(TagImageTransfer.settings(), null))
                .setNegativeButton("取消", null)
                .show();
    }

    private SeekBar slider(LinearLayout parent, String name, int value, int max, Value change) {
        final TextView label = text(name + "  " + value, 14, MUTED);
        addSpaced(parent, label, 10);
        SeekBar bar = new SeekBar(this);
        bar.setMax(max);
        bar.setProgress(Math.max(0, Math.min(max, value)));
        bar.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
            @Override
            public void onProgressChanged(SeekBar seek, int progress, boolean fromUser) {
                label.setText(name + "  " + progress);
                change.set(progress);
            }

            @Override
            public void onStartTrackingTouch(SeekBar seek) {
            }

            @Override
            public void onStopTrackingTouch(SeekBar seek) {
            }
        });
        addSpaced(parent, bar, 2);
        return bar;
    }

    /* The ring walks 96 steps of `period` * 10 ms. */
    private static String lapSeconds(int period) {
        return String.format(Locale.ROOT, "%.1f 秒", 96 * period * 10 / 1000.0);
    }

    private static String describeSettings(byte[] s) {
        if (s == null || s.length < 6) {
            return "价签没有返回灯光设置。";
        }
        int flags = s[0] & 0xff;
        String mode = (flags & TagImageTransfer.LIGHT_RING) != 0
                ? "彩环 " + lapSeconds(s[5] & 0xff)
                : String.format(Locale.ROOT, "固定色 R%d G%d B%d",
                        s[2] & 0xff, s[3] & 0xff, s[4] & 0xff);
        return ((flags & TagImageTransfer.LIGHT_ON) != 0 ? "灯光开" : "灯光关") +
                " · 亮度 " + (s[1] & 0xff) + "% · " + mode +
                ((flags & TagImageTransfer.LIGHT_WHITE) != 0 ? " · 白灯指示开" : " · 白灯指示关");
    }

    private void beginScan(TagImageTransfer transfer, byte[] expectedTagId) {
        if (adapter == null || !adapter.isEnabled()) {
            status.setText("请先在手机设置中开启 NFC。");
            return;
        }
        if (!enableForegroundReader()) {
            status.setText("未能开启 NFC 读写，请保持应用在前台后重试。");
            return;
        }
        Job job = new Job(transfer, expectedTagId);
        current = job;
        switch (transfer.operation) {
            case WRITE:
                status.setText("把手机贴在已供电的价签上并保持不动，直到写入完成。");
                break;
            case READ:
                status.setText("把手机贴在已供电的价签上并保持不动，直到读回完成。");
                break;
            case HISTORY:
                status.setText("把手机贴近价签读取历史图片列表。");
                break;
            case RESTORE:
                status.setText("请贴近同一块价签，等待图片切换确认。");
                break;
            case SETTINGS:
                status.setText("把手机贴近价签，写入或读取灯光设置。");
                break;
        }
        progressBar.setProgress(0);
        setControls();
        acceptTag(job, foregroundTag);
        main.postDelayed(() -> {
            if (job == current && !job.started) {
                endScan(job, "等待价签超时，可以重新开始。");
            }
        }, TAG_WAIT_MS);
        main.postDelayed(() -> endScan(job, "传输超时，可以重新开始。"), TRANSFER_BUDGET_MS);
    }

    private boolean enableForegroundReader() {
        if (readerEnabled) {
            return true;
        }
        if (adapter == null || !adapter.isEnabled()) {
            return false;
        }
        int generation = ++readerGeneration;
        try {
            adapter.enableReaderMode(this, tag -> main.post(() -> {
                if (readerEnabled && generation == readerGeneration) {
                    // An explicit operation can reuse a tag already in the field.
                    foregroundTag = tag;
                    acceptTag(current, tag);
                }
            }), NfcAdapter.FLAG_READER_NFC_A | NfcAdapter.FLAG_READER_SKIP_NDEF_CHECK |
                    NfcAdapter.FLAG_READER_NO_PLATFORM_SOUNDS, null);
            readerEnabled = true;
            return true;
        } catch (IllegalStateException failure) {
            return false;
        }
    }

    private void acceptTag(Job job, Tag tag) {
        if (tag != null && job != null && job.active() && !job.claimed) {
            job.claimed = true;
            try {
                worker.execute(() -> runOnTag(job, tag));
            } catch (java.util.concurrent.RejectedExecutionException closed) {
                job.stopped = true;
            }
        }
    }

    private void runOnTag(Job job, Tag tag) {
        if (!job.active()) {
            return;
        }
        byte[] id = tag.getId();
        if (job.tagId != null && !Arrays.equals(job.tagId, id)) {
            waitForRetap(job, tag, "请贴回同一块价签。");
            return;
        }
        NfcA nfc = NfcA.get(tag);
        if (nfc == null) {
            waitForRetap(job, tag, "请贴近支持 NFC-A 的价签。");
            return;
        }
        try {
            nfc.connect();
        } catch (IOException | SecurityException unavailable) {
            waitForRetap(job, tag, "请重新贴近价签。");
            return;
        } catch (UnsupportedOperationException unavailable) {
            main.post(() -> endScan(job, message(unavailable, "此标签无法建立 NFC-A 连接。")));
            return;
        }
        job.started = true;
        if (job.tagId == null) {
            job.tagId = id;
        }
        try (NfcA connection = nfc) {
            TagImageTransfer.Result result = job.transfer.run(connection, new TagImageTransfer.Progress() {
                private int last = -200;

                @Override
                public boolean active() {
                    return job.active();
                }

                @Override
                public void changed(int offset) {
                    if (Math.abs(offset - last) >= 200 ||
                            offset == TagImageTransfer.IMAGE_BYTES || offset == 0) {
                        last = offset;
                        main.post(() -> {
                            if (current == job) {
                                progressBar.setProgress(offset);
                                status.setText((job.transfer.isWriting() ? "写入 " : "读取 ") +
                                        offset + " / " + TagImageTransfer.IMAGE_BYTES +
                                        " B，请保持贴近。");
                            }
                        });
                    }
                }
            });
            main.post(() -> finishScan(job, result));
        } catch (TagLostException | SecurityException lost) {
            waitForRetap(job, tag, "已离开感应区。请再次贴近同一价签继续传输。");
        } catch (TagImageTransfer.Interrupted cancelled) {
            main.post(() -> endScan(job, "操作已取消。"));
        } catch (IOException | RuntimeException failure) {
            main.post(() -> endScan(job, message(failure, "NFC 传输失败。")));
        }
    }

    private void waitForRetap(Job job, Tag tag, String text) {
        main.post(() -> {
            if (current == job) {
                job.claimed = false;
                if (foregroundTag == tag) {
                    foregroundTag = null;
                }
                status.setText(text);
                acceptTag(job, foregroundTag);
            }
        });
    }

    private void finishScan(Job job, TagImageTransfer.Result result) {
        if (job != current) {
            return;
        }
        switch (job.transfer.operation) {
            case WRITE:
                endScan(job, "价签已校验并接收图片。可移开手机，等待屏幕刷新。");
                return;
            case HISTORY:
                showHistory(job, result.history);
                return;
            case RESTORE:
                endScan(job, "价签已确认切换历史图片。可移开手机，等待屏幕刷新。");
                return;
            case SETTINGS:
                if (result.settings != null) {
                    lightSettings = result.settings.clone();
                }
                endScan(job, describeSettings(result.settings));
                return;
            case READ:
                try {
                    display(result.image);
                    endScan(job, "整图校验通过，可以保存 PNG。");
                } catch (IllegalArgumentException badFrame) {
                    endScan(job, badFrame.getMessage());
                }
        }
    }

    private void showHistory(Job job, TagImageTransfer.HistoryEntry[] entries) {
        if (entries.length == 0) {
            endScan(job, "价签暂未保留历史图片。");
            return;
        }
        endScan(job, "历史图片按更新时间从近到远排列。");
        String[] labels = new String[entries.length];
        String[] ages = {"上一张", "前两张", "前三张"};
        for (int i = 0; i < entries.length; ++i) {
            labels[i] = String.format(Locale.ROOT, "%s · %08X", ages[i], entries[i].crc);
        }
        new AlertDialog.Builder(this)
                .setTitle("切换历史图片")
                .setItems(labels, (dialog, selection) ->
                        beginScan(TagImageTransfer.restore(entries[selection]), job.tagId))
                .setNegativeButton("取消", null)
                .show();
    }

    private void endScan(Job job, String text) {
        if (job == null || job != current) {
            return;
        }
        job.stopped = true;
        current = null;
        status.setText(text);
        setControls();
    }

    private static String message(Exception error, String fallback) {
        String detail = error.getLocalizedMessage();
        return detail == null || detail.trim().isEmpty() ? fallback : detail;
    }

    @Override
    protected void onResume() {
        super.onResume();
        enableForegroundReader();
    }

    @Override
    protected void onPause() {
        foregroundTag = null;
        endScan(current, "已退出前台读写。");
        if (readerEnabled) {
            readerEnabled = false;
            ++readerGeneration;
            adapter.disableReaderMode(this);
        }
        super.onPause();
    }

    @Override
    public void onSaveInstanceState(Bundle state) {
        super.onSaveInstanceState(state);
        state.putByteArray("image", displayed);
        state.putByteArray("saveImage", saving);
    }

    @Override
    protected void onDestroy() {
        destroyed = true;
        if (editDialog != null) {
            editDialog.dismiss();
        }
        main.removeCallbacksAndMessages(null);
        worker.shutdownNow();
        super.onDestroy();
    }
}
