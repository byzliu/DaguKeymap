package dev.dagu.keymap;

import android.app.Activity;
import android.content.Intent;
import android.content.res.ColorStateList;
import android.content.res.Configuration;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.graphics.drawable.RippleDrawable;
import android.graphics.drawable.StateListDrawable;
import android.os.Bundle;
import android.os.SystemClock;
import android.text.TextUtils;
import android.util.SparseBooleanArray;
import android.view.Gravity;
import android.view.InputDevice;
import android.view.KeyEvent;
import android.view.View;
import android.view.WindowInsetsController;
import android.widget.Button;
import android.widget.CompoundButton;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.Switch;
import android.widget.TextView;

import java.io.FileDescriptor;
import java.io.PrintWriter;
import java.util.Arrays;

public final class KeyTestActivity extends Activity {
    private static final int INK = 0xff152b31, MUTED = 0xff486068, BG = 0xfff0f4f2;
    private static final int PAPER = 0xffffffff, GREEN = 0xff12624f, TINT = 0xffc8ebd4;
    private static final int LIGHT_INK = 0xffc6dcd4, DIVIDER = 0xffe8efeb;
    private static final int MATCH = LinearLayout.LayoutParams.MATCH_PARENT;
    private static final int WRAP = LinearLayout.LayoutParams.WRAP_CONTENT;
    private static final int LEFT = 1, RIGHT = 2, BOTH = LEFT | RIGHT;
    private static final String[] ROW = {"1", "2", "3", "4", "5", "6", "7", "8", "9", "0", "−", "="};
    private static final int[] OPTION_BITS = {MapOptions.ENABLED, MapOptions.WIN, MapOptions.FUNCTION,
            MapOptions.ESC, MapOptions.REPEAT, MapOptions.DUAL_ALT, MapOptions.REVERSE_WHEEL, MapOptions.SIDE_NAVIGATION};
    private static final String[] OPTION_NAMES = {"启用键盘映射", "Win 键映射", "左 Alt + 数字排",
            "标准 Esc", "长按连发", "左右 Alt 组合", "反转鼠标滚轮", "侧键前进／后退"};

    private final Switch[] optionSwitches = new Switch[OPTION_BITS.length];
    private boolean syncingOptions, testPage;
    private final TextView[] caps = new TextView[ROW.length];
    private final int[] downs = new int[ROW.length], ups = new int[ROW.length];
    private final int[] rowDown = new int[ROW.length], rowUp = new int[ROW.length];
    private final int[] shifted = new int[ROW.length];
    private int altDown, altUp, altDirty, wrongScan, winDown, winUp, winE, winR, winBackspace, winLeft, winGrave;
    private int rightAlt, rightAltUp, tabWithAlt, repeats, goodShiftF, lastDevice = -1;
    private int winCanceled, winChordUps;
    private final SparseBooleanArray heldWinChords = new SparseBooleanArray();
    private int escDown, escUp, escRepeat, escBadScan, escScan = -1;
    private int aDown, aRepeat, aUp, aPairs, aInstantPairs, aDevice = -1;
    private long aStartedAt = -1, aLastDuration = -1, aLongestDuration = -1;
    private int heldAltSides, altDevice = -1, activeAltFirst, lastAltFirst, lastAltRelease;
    private int dualAltDown, dualAltUp, dualAltLeftFirst, dualAltRightFirst, dualAltLeftLast, dualAltRightLast;
    private String last = "等待按键", detail = "";
    private TextView current, modifiers, gridLabel, winIndicator;
    private TextView escStatus, escSignature, aStatus, aTiming, altStatus, altOrder;
    private final StringBuilder sequence = new StringBuilder();
    private final StringBuilder timingSequence = new StringBuilder();
    private final Runnable holdClock = new Runnable() {
        @Override public void run() {
            if (!testPage || !hasWindowFocus() || aStartedAt < 0 || aTiming == null) return;
            refreshHoldTime();
            aTiming.postDelayed(this, 125);
        }
    };

    @Override public void onCreate(Bundle state) {
        super.onCreate(state);
        styleSystemBars();
        testPage = state == null ? getIntent().getBooleanExtra("test", false) : state.getBoolean("testPage");
        draw();
    }

    @SuppressWarnings("deprecation")
    private void styleSystemBars() {
        getWindow().setStatusBarColor(BG);
        getWindow().setNavigationBarColor(BG);
        int lightBars = WindowInsetsController.APPEARANCE_LIGHT_STATUS_BARS
                | WindowInsetsController.APPEARANCE_LIGHT_NAVIGATION_BARS;
        View decor = getWindow().getDecorView();
        WindowInsetsController controller = decor.getWindowInsetsController();
        if (controller != null) controller.setSystemBarsAppearance(lightBars, lightBars);
        else decor.setSystemUiVisibility(
                View.SYSTEM_UI_FLAG_LIGHT_STATUS_BAR | View.SYSTEM_UI_FLAG_LIGHT_NAVIGATION_BAR);
    }

    @Override protected void onNewIntent(Intent intent) {
        super.onNewIntent(intent);
        setIntent(intent);
        showPage(intent.getBooleanExtra("test", false));
    }

    @Override protected void onSaveInstanceState(Bundle state) {
        super.onSaveInstanceState(state);
        state.putBoolean("testPage", testPage);
    }

    @Override protected void onResume() {
        super.onResume();
        if (!testPage) syncOptions();
    }

    @Override protected void onPause() {
        super.onPause();
        abandonHeldKeys();
    }

    @Override public void onWindowFocusChanged(boolean hasFocus) {
        super.onWindowFocusChanged(hasFocus);
        if (!hasFocus) abandonHeldKeys();
    }

    @Override public void onConfigurationChanged(Configuration config) {
        super.onConfigurationChanged(config);
        draw();
    }

    private void showPage(boolean test) {
        if (test == testPage) return;
        abandonHeldKeys();
        testPage = test;
        draw(true);
    }

    private void draw() {
        draw(false);
    }

    private void draw(boolean animate) {
        if (aTiming != null) aTiming.removeCallbacks(holdClock);
        Arrays.fill(optionSwitches, null);
        Arrays.fill(caps, null);
        current = modifiers = gridLabel = winIndicator = null;
        escStatus = escSignature = aStatus = aTiming = altStatus = altOrder = null;

        int width = getResources().getConfiguration().screenWidthDp;
        int edge = dp(width >= 650 ? 30 : 16);
        int contentWidth = width >= 910 ? dp(850) : MATCH;

        LinearLayout root = column();
        root.setBackgroundColor(BG);
        root.setGravity(Gravity.CENTER_HORIZONTAL);
        root.setPadding(edge, dp(8), edge, 0);

        LinearLayout header = column();
        root.addView(header, new LinearLayout.LayoutParams(contentWidth, WRAP));
        LinearLayout titlebar = new LinearLayout(this);
        titlebar.setGravity(Gravity.CENTER_VERTICAL);
        titlebar.setMinimumHeight(dp(48));
        header.addView(titlebar, new LinearLayout.LayoutParams(MATCH, WRAP));
        TextView title = label("原装键盘映射", 23, INK, true);
        title.setAccessibilityHeading(true);
        titlebar.addView(title, new LinearLayout.LayoutParams(0, WRAP, 1));
        if (testPage) {
            Button clear = button("清空");
            clear.setOnClickListener(new View.OnClickListener() {
                @Override public void onClick(View view) { reset(); }
            });
            titlebar.addView(clear);
        }

        LinearLayout nav = new LinearLayout(this);
        header.addView(nav, top(MATCH, WRAP, 6));
        addTab(nav, "设置", false);
        addTab(nav, "键位测试", true);

        ScrollView scroll = new ScrollView(this);
        scroll.setClipToPadding(false);
        scroll.setPadding(0, dp(14), 0, dp(24));
        root.addView(scroll, new LinearLayout.LayoutParams(contentWidth, 0, 1));
        LinearLayout page = column();
        page.setAccessibilityPaneTitle(testPage ? "键位测试" : "设置");
        scroll.addView(page, new ScrollView.LayoutParams(MATCH, WRAP));
        if (testPage) drawTest(page, width);
        else drawOptions(page);
        if (animate) page.setAlpha(0.6f);
        setContentView(root);
        if (animate) page.animate().alpha(1).setDuration(140).start();

        if (testPage) {
            refresh();
            if (aStartedAt >= 0) aTiming.post(holdClock);
        } else {
            syncOptions();
        }
    }

    private void addTab(LinearLayout bar, String name, boolean test) {
        Button tab = button(name);
        boolean selected = testPage == test;
        tab.setSelected(selected);
        tab.setTextColor(selected ? GREEN : INK);
        tab.setBackground(new RippleDrawable(ColorStateList.valueOf(0x2812624f),
                shape(selected ? TINT : PAPER, 13), null));
        tab.setOnClickListener(new View.OnClickListener() {
            @Override public void onClick(View view) { showPage(test); }
        });
        LinearLayout.LayoutParams params = new LinearLayout.LayoutParams(0, WRAP, 1);
        if (test) params.leftMargin = dp(8);
        bar.addView(tab, params);
    }

    private void drawOptions(LinearLayout page) {
        boolean wide = getResources().getConfiguration().screenWidthDp >= 720
                && getResources().getConfiguration().fontScale < 1.3f;
        LinearLayout groups = new LinearLayout(this);
        groups.setOrientation(wide ? LinearLayout.HORIZONTAL : LinearLayout.VERTICAL);
        groups.setBaselineAligned(false);
        page.addView(groups, new LinearLayout.LayoutParams(MATCH, WRAP));
        LinearLayout keyboardGroup = column(), mouseGroup = column();
        groups.addView(keyboardGroup, wide ? new LinearLayout.LayoutParams(0, WRAP, 1.15f)
                : new LinearLayout.LayoutParams(MATCH, WRAP));
        LinearLayout.LayoutParams mouseLayout = wide ? new LinearLayout.LayoutParams(0, WRAP, 1)
                : new LinearLayout.LayoutParams(MATCH, WRAP);
        if (wide) mouseLayout.leftMargin = dp(16);
        else mouseLayout.topMargin = dp(16);
        groups.addView(mouseGroup, mouseLayout);
        LinearLayout functions = column();
        functions.setBackground(shape(PAPER, 18));
        LinearLayout mouse = column();
        mouse.setBackground(shape(PAPER, 18));
        for (int i = 0; i < OPTION_BITS.length; i++) {
            int bit = OPTION_BITS[i];
            Switch option = new Switch(this);
            option.setText(OPTION_NAMES[i]);
            option.setTextColor(new ColorStateList(
                    new int[][] {{-android.R.attr.state_enabled}, {}}, new int[] {MUTED, INK}));
            option.setTextSize(17);
            option.setShowText(false);
            option.setGravity(Gravity.CENTER_VERTICAL);
            option.setMinimumHeight(dp(60));
            option.setSwitchPadding(dp(16));
            option.setPadding(dp(18), dp(8), dp(18), dp(8));
            option.setThumbTintList(new ColorStateList(
                    new int[][] {{-android.R.attr.state_enabled}, {android.R.attr.state_checked}, {}},
                    new int[] {0xffa6b4ad, GREEN, 0xff657972}));
            option.setTrackTintList(new ColorStateList(
                    new int[][] {{-android.R.attr.state_enabled}, {android.R.attr.state_checked}, {}},
                    new int[] {0xff9dafa6, GREEN, 0xff677f75}));
            option.setOnCheckedChangeListener(new CompoundButton.OnCheckedChangeListener() {
                @Override public void onCheckedChanged(CompoundButton view, boolean checked) {
                    if (syncingOptions) return;
                    int flags = MapOptions.read(KeyTestActivity.this);
                    MapOptions.write(KeyTestActivity.this, checked ? flags | bit : flags & ~bit);
                    syncOptions();
                }
            });
            optionSwitches[i] = option;
            if (bit == MapOptions.ENABLED) {
                option.setTypeface(Typeface.DEFAULT, Typeface.BOLD);
                option.setBackground(new RippleDrawable(ColorStateList.valueOf(0x2812624f), shape(TINT, 18), null));
                keyboardGroup.addView(option, new LinearLayout.LayoutParams(MATCH, WRAP));
            } else {
                LinearLayout group = (bit & MapOptions.MOUSE) != 0 ? mouse : functions;
                if (group.getChildCount() != 0) {
                    View divider = new View(this);
                    divider.setBackgroundColor(DIVIDER);
                    LinearLayout.LayoutParams line = new LinearLayout.LayoutParams(MATCH, dp(1));
                    line.leftMargin = line.rightMargin = dp(18);
                    group.addView(divider, line);
                }
                group.addView(option, new LinearLayout.LayoutParams(MATCH, WRAP));
            }
        }
        keyboardGroup.addView(functions, top(MATCH, WRAP, 12));
        TextView mouseTitle = label("蓝牙鼠标", 17, INK, true);
        mouseTitle.setAccessibilityHeading(true);
        mouseGroup.addView(mouseTitle, new LinearLayout.LayoutParams(MATCH, WRAP));
        mouseGroup.addView(mouse, top(MATCH, WRAP, 8));
    }

    private void syncOptions() {
        if (optionSwitches[0] == null) return;
        int flags = MapOptions.read(this);
        syncingOptions = true;
        for (int i = 0; i < optionSwitches.length; i++) {
            Switch option = optionSwitches[i];
            option.setChecked((flags & OPTION_BITS[i]) != 0);
            option.setEnabled(i == 0 || (OPTION_BITS[i] & MapOptions.MOUSE) != 0 || (flags & MapOptions.ENABLED) != 0);
        }
        syncingOptions = false;
    }

    private void drawTest(LinearLayout page, int width) {
        LinearLayout panel = card(INK);
        page.addView(panel, new LinearLayout.LayoutParams(MATCH, WRAP));
        current = label(last, 32, PAPER, true);
        current.setAccessibilityLiveRegion(View.ACCESSIBILITY_LIVE_REGION_POLITE);
        modifiers = label(detail, 14, LIGHT_INK, false);
        modifiers.setMinimumHeight(dp(19));
        panel.addView(current);
        panel.addView(modifiers, top(MATCH, WRAP, 4));

        boolean wide = width >= 720 && getResources().getConfiguration().fontScale < 1.3f;
        LinearLayout metrics = new LinearLayout(this);
        metrics.setOrientation(wide ? LinearLayout.HORIZONTAL : LinearLayout.VERTICAL);
        page.addView(metrics, top(MATCH, WRAP, 10));
        LinearLayout escCard = metric(metrics, "Esc", wide);
        escStatus = metricLine(escCard, INK);
        escSignature = metricLine(escCard, MUTED);
        LinearLayout repeatCard = metric(metrics, "A · 长按连发", wide);
        aStatus = metricLine(repeatCard, INK);
        aTiming = metricLine(repeatCard, MUTED);
        LinearLayout altCard = metric(metrics, "左右 Alt", wide);
        altStatus = metricLine(altCard, INK);
        altOrder = metricLine(altCard, MUTED);

        LinearLayout heading = new LinearLayout(this);
        heading.setBaselineAligned(false);
        heading.setGravity(Gravity.CENTER_VERTICAL);
        page.addView(heading, top(MATCH, WRAP, 16));
        gridLabel = label("", 17, INK, true);
        gridLabel.setAccessibilityHeading(true);
        heading.addView(gridLabel, new LinearLayout.LayoutParams(0, WRAP, 1));
        winIndicator = label("", 14, GREEN, true);
        heading.addView(winIndicator);

        int columns = width >= 620 && getResources().getConfiguration().fontScale < 1.4f ? 6 : 4;
        for (int i = 0; i < ROW.length; i += columns) {
            LinearLayout row = new LinearLayout(this);
            page.addView(row, top(MATCH, WRAP, 8));
            for (int j = i; j < i + columns; j++) {
                TextView cap = label("F" + (j + 1) + "\n" + ROW[j], 16, INK, true);
                cap.setGravity(Gravity.CENTER);
                cap.setMinimumHeight(dp(61));
                cap.setPadding(dp(4), dp(8), dp(4), dp(8));
                StateListDrawable background = new StateListDrawable();
                background.addState(new int[] {android.R.attr.state_selected}, shape(TINT, 11));
                background.addState(new int[0], shape(PAPER, 11));
                cap.setBackground(background);
                cap.setTextColor(new ColorStateList(new int[][] {{android.R.attr.state_selected}, {}},
                        new int[] {GREEN, INK}));
                LinearLayout.LayoutParams cell = new LinearLayout.LayoutParams(0, WRAP, 1);
                if (j > i) cell.leftMargin = dp(7);
                row.addView(cap, cell);
                caps[j] = cap;
            }
        }
    }

    private LinearLayout metric(LinearLayout container, String name, boolean wide) {
        LinearLayout section = card(PAPER);
        LinearLayout.LayoutParams params = wide
                ? new LinearLayout.LayoutParams(0, MATCH, 1)
                : new LinearLayout.LayoutParams(MATCH, WRAP);
        if (container.getChildCount() != 0) {
            if (wide) params.leftMargin = dp(8);
            else params.topMargin = dp(8);
        }
        container.addView(section, params);
        TextView heading = label(name, 17, INK, true);
        heading.setAccessibilityHeading(true);
        section.addView(heading);
        return section;
    }

    private TextView metricLine(LinearLayout card, int color) {
        TextView line = label("", 14, color, false);
        card.addView(line, top(MATCH, WRAP, 4));
        return line;
    }

    @Override public boolean dispatchKeyEvent(KeyEvent key) {
        if (!testPage || !hasWindowFocus()) return super.dispatchKeyEvent(key);
        int code = key.getKeyCode();
        boolean down = key.getAction() == KeyEvent.ACTION_DOWN;
        if (!down && key.getAction() != KeyEvent.ACTION_UP) return super.dispatchKeyEvent(key);

        boolean f = code >= KeyEvent.KEYCODE_F1 && code <= KeyEvent.KEYCODE_F12;
        int scan = key.getScanCode();
        boolean number = (code >= KeyEvent.KEYCODE_0 && code <= KeyEvent.KEYCODE_9)
                || code == KeyEvent.KEYCODE_MINUS || code == KeyEvent.KEYCODE_EQUALS;
        boolean winChord = key.isMetaPressed() && (code == KeyEvent.KEYCODE_E || code == KeyEvent.KEYCODE_R
                || code == KeyEvent.KEYCODE_DEL || code == KeyEvent.KEYCODE_DPAD_LEFT || code == KeyEvent.KEYCODE_GRAVE);
        boolean winChordUp = !down && heldWinChords.get(code);
        boolean altTab = code == KeyEvent.KEYCODE_TAB && key.isAltPressed();
        boolean alt = code == KeyEvent.KEYCODE_ALT_LEFT || code == KeyEvent.KEYCODE_ALT_RIGHT;
        if (!(f || number || winChord || winChordUp || alt || altTab || code == KeyEvent.KEYCODE_META_LEFT
                || code == KeyEvent.KEYCODE_ESCAPE || code == KeyEvent.KEYCODE_A)) {
            return super.dispatchKeyEvent(key);
        }

        lastDevice = key.getDeviceId();
        boolean first = down && key.getRepeatCount() == 0;
        String name = KeyEvent.keyCodeToString(code).replace("KEYCODE_", "");
        if (winChord && down) heldWinChords.put(code, true);
        if (winChordUp) {
            heldWinChords.delete(code);
            winChordUps++;
        }
        if (f) {
            int i = code - KeyEvent.KEYCODE_F1;
            if (first) downs[i]++;
            if (!down) ups[i]++;
            if (key.isAltPressed()) altDirty++;
            if (scan != (i < 10 ? 59 + i : 87 + i - 10)) wrongScan++;
            if (down && !first) repeats++;
            if (first && key.isShiftPressed()) goodShiftF++;
        } else if (number && scan >= 2 && scan <= 13) {
            if (first) rowDown[scan - 2]++;
            if (!down) rowUp[scan - 2]++;
            if (first && key.isShiftPressed()) shifted[scan - 2]++;
        } else if (code == KeyEvent.KEYCODE_META_LEFT) {
            name = "左 Win";
            if (first) winDown++;
            if (!down) winUp++;
            if (key.isCanceled()) winCanceled++;
        } else if (alt) {
            int side = code == KeyEvent.KEYCODE_ALT_LEFT ? LEFT : RIGHT;
            name = side == LEFT ? "左 Alt" : "右 Alt";
            trackAlt(key, side, down, first);
        } else if (altTab && first) {
            tabWithAlt++;
        } else if (code == KeyEvent.KEYCODE_ESCAPE) {
            name = "Esc";
            if (first) escDown++;
            if (!down) escUp++;
            if (down && !first) escRepeat++;
            if (scan != 1) escBadScan++;
            escScan = scan;
        } else if (code == KeyEvent.KEYCODE_A) {
            trackA(key, down, first);
        }

        if (winChord && first) {
            switch (code) {
                case KeyEvent.KEYCODE_E: winE++; break;
                case KeyEvent.KEYCODE_R: winR++; break;
                case KeyEvent.KEYCODE_DEL: winBackspace++; break;
                case KeyEvent.KEYCODE_DPAD_LEFT: winLeft++; break;
                case KeyEvent.KEYCODE_GRAVE: winGrave++; break;
            }
        }
        String mods = (key.isMetaPressed() && code != KeyEvent.KEYCODE_META_LEFT ? "Win + " : "")
                + (key.isCtrlPressed() ? "Ctrl + " : "")
                + (key.isAltPressed() && !alt ? "Alt + " : "")
                + (key.isShiftPressed() ? "Shift + " : "");
        last = mods + name;
        InputDevice device = key.getDevice();
        String action = key.isCanceled() ? "取消" : down ? (first ? "按下" : "连发 " + key.getRepeatCount()) : "抬起";
        detail = action + "  ·  键码 " + code + "  ·  扫描码 " + scan
                + (device != null ? "  ·  " + device.getName() : "");

        // Keep only a bounded tail of the explicitly displayed keys, in memory.
        trimSequence(sequence);
        sequence.append(code).append(down ? '+' : '-').append('/')
                .append(Integer.toHexString(key.getMetaState())).append(' ');
        if (alt || code == KeyEvent.KEYCODE_ESCAPE || code == KeyEvent.KEYCODE_A) {
            trimSequence(timingSequence);
            timingSequence.append(code).append(down ? '+' : '-').append('/')
                    .append(key.getRepeatCount()).append('/').append(scan).append('@')
                    .append(key.getEventTime()).append(key.isCanceled() ? "! " : " ");
        }
        refresh();
        return true;
    }

    private void trackA(KeyEvent key, boolean down, boolean first) {
        if (down) {
            if (first) {
                aDown++;
                if (aStartedAt < 0) {
                    aDevice = key.getDeviceId();
                    aStartedAt = key.getEventTime();
                    aTiming.postDelayed(holdClock, 125);
                }
            } else {
                aRepeat++;
            }
            return;
        }

        aUp++;
        if (aStartedAt < 0 || key.getDeviceId() != aDevice) return;
        if (!key.isCanceled()) {
            aLastDuration = Math.max(0L, key.getEventTime() - aStartedAt);
            aLongestDuration = Math.max(aLongestDuration, aLastDuration);
            aPairs++;
            if (aLastDuration == 0) aInstantPairs++;
        }
        clearAHold();
    }

    private void trackAlt(KeyEvent key, int side, boolean down, boolean first) {
        if (side == LEFT) {
            if (first) altDown++;
            if (!down) altUp++;
        } else {
            if (first) rightAlt++;
            if (!down) rightAltUp++;
        }

        if (first) {
            if (heldAltSides == 0) altDevice = key.getDeviceId();
            if (key.getDeviceId() != altDevice) return;
            heldAltSides |= side;
            if (heldAltSides != BOTH || activeAltFirst != 0) return;
            if (side == RIGHT) {
                activeAltFirst = LEFT;
                dualAltLeftFirst++;
            } else {
                activeAltFirst = RIGHT;
                dualAltRightFirst++;
            }
            dualAltDown++;
        } else if (!down && key.getDeviceId() == altDevice && (heldAltSides & side) != 0) {
            if (key.isCanceled()) {
                clearAltHold();
                return;
            }
            heldAltSides &= ~side;
            if (heldAltSides != 0) return;
            if (activeAltFirst != 0) {
                dualAltUp++;
                if (side == LEFT) dualAltLeftLast++;
                else dualAltRightLast++;
                lastAltFirst = activeAltFirst;
                lastAltRelease = side;
            }
            clearAltHold();
        }
    }

    private void refresh() {
        if (!testPage || current == null) return;
        showText(current, last);
        showText(modifiers, detail);

        int paired = 0;
        for (int i = 0; i < ROW.length; i++) {
            boolean seen = downs[i] > 0 && ups[i] > 0;
            if (seen) paired++;
            TextView cap = caps[i];
            if (cap.isSelected() != seen || cap.getContentDescription() == null) {
                cap.setSelected(seen);
                cap.setContentDescription("左 Alt 加 " + ROW[i] + "，F" + (i + 1) + "，"
                        + (seen ? "已收到按下和抬起" : "等待测试"));
            }
        }
        showText(gridLabel, "左 Alt + 数字排   " + paired + " / " + ROW.length);
        boolean winSeen = winDown > 0 && winUp > 0;
        if (winIndicator.isSelected() != winSeen || winIndicator.getContentDescription() == null) {
            winIndicator.setSelected(winSeen);
            winIndicator.setText(winSeen ? "左 Win  ✓" : "左 Win  —");
            winIndicator.setContentDescription(winSeen ? "左 Win 已收到按下和抬起" : "左 Win 等待测试");
        }
        showText(escStatus, "按下 " + escDown + "  ·  抬起 " + escUp);
        String scan = escScan < 0 ? "目标扫描码 1" : "扫描码 " + escScan;
        showText(escSignature, "键码 111  ·  " + scan + (escBadScan > 0 ? "  ·  异常 " + escBadScan : ""));
        showText(aStatus, "初按 " + aDown + "  ·  连发 " + aRepeat + "  ·  抬起 " + aUp);
        refreshHoldTime();
        showText(altStatus, "同按 " + dualAltDown + "  ·  最后松开 " + dualAltUp);
        if (heldAltSides == BOTH) {
            showText(altOrder, pressOrder(activeAltFirst) + "  ·  均按住");
        } else if (heldAltSides != 0) {
            showText(altOrder, (heldAltSides == LEFT ? "左 Alt" : "右 Alt") + " 按住");
        } else if (lastAltFirst != 0) {
            showText(altOrder, pressOrder(lastAltFirst) + "  ·  " + (lastAltRelease == LEFT ? "左" : "右") + "键最后松开");
        } else {
            showText(altOrder, "—");
        }
    }

    private void refreshHoldTime() {
        String duration = aStartedAt >= 0
                ? "按住 " + Math.max(0L, SystemClock.uptimeMillis() - aStartedAt) + " ms"
                : aLastDuration < 0 ? "时长 —" : "上次 " + aLastDuration + " ms";
        showText(aTiming, "成对 " + aPairs + "  ·  " + duration
                + (aLongestDuration >= 0 ? "  ·  最长 " + aLongestDuration + " ms" : "")
                + (aInstantPairs > 0 ? "\n0 ms 点击 " + aInstantPairs : ""));
    }

    private void reset() {
        for (int[] counts : new int[][] {downs, ups, rowDown, rowUp, shifted}) Arrays.fill(counts, 0);
        altDown = altUp = altDirty = wrongScan = winDown = winUp = winE = winR = winBackspace = winLeft = winGrave = 0;
        rightAlt = rightAltUp = tabWithAlt = repeats = goodShiftF = winCanceled = winChordUps = 0;
        escDown = escUp = escRepeat = escBadScan = 0;
        escScan = -1;
        aDown = aRepeat = aUp = aPairs = aInstantPairs = 0;
        aLastDuration = aLongestDuration = -1;
        dualAltDown = dualAltUp = dualAltLeftFirst = dualAltRightFirst = dualAltLeftLast = dualAltRightLast = 0;
        lastAltFirst = lastAltRelease = 0;
        lastDevice = -1;
        sequence.setLength(0);
        timingSequence.setLength(0);
        last = "等待按键";
        detail = "";
        abandonHeldKeys();
    }

    private void abandonHeldKeys() {
        if (aStartedAt >= 0 || heldAltSides != 0 || heldWinChords.size() > 0) {
            last = "等待按键";
            detail = "";
        }
        clearAHold();
        clearAltHold();
        heldWinChords.clear();
        refresh();
    }

    private void clearAHold() {
        aStartedAt = -1;
        aDevice = -1;
        if (aTiming != null) aTiming.removeCallbacks(holdClock);
    }

    private void clearAltHold() {
        heldAltSides = 0;
        altDevice = -1;
        activeAltFirst = 0;
    }

    @Override public void dump(String prefix, FileDescriptor fd, PrintWriter w, String[] args) {
        super.dump(prefix, fd, w, args);
        w.println(prefix + "DaguKeyTest device=" + lastDevice + " flags=" + MapOptions.read(this));
        w.println(prefix + "F.down=" + Arrays.toString(downs) + " F.up=" + Arrays.toString(ups));
        w.println(prefix + "row.down=" + Arrays.toString(rowDown) + " row.up=" + Arrays.toString(rowUp) + " shift=" + Arrays.toString(shifted));
        w.println(prefix + "alt.down=" + altDown + " alt.up=" + altUp + " F.withAlt=" + altDirty + " F.badScan=" + wrongScan
                + " F.repeat=" + repeats + " F.withShift=" + goodShiftF + " rightAlt=" + rightAlt + " altTab=" + tabWithAlt
                + " rightAlt.up=" + rightAltUp);
        w.println(prefix + "win.down=" + winDown + " win.up=" + winUp + " win.E=" + winE + " win.R=" + winR
                + " win.del=" + winBackspace + " win.left=" + winLeft + " win.grave=" + winGrave
                + " win.cancel=" + winCanceled + " win.chordUp=" + winChordUps);
        w.println(prefix + "esc.down=" + escDown + " esc.up=" + escUp + " esc.repeat=" + escRepeat
                + " esc.code=111 esc.scan=" + escScan + " esc.badScan=" + escBadScan);
        w.println(prefix + "A.down=" + aDown + " A.repeat=" + aRepeat + " A.up=" + aUp + " A.pairs=" + aPairs
                + " A.instantPairs=" + aInstantPairs + " A.lastMs=" + aLastDuration + " A.longestMs=" + aLongestDuration
                + " A.held=" + (aStartedAt >= 0));
        w.println(prefix + "dualAlt.down=" + dualAltDown + " dualAlt.up=" + dualAltUp + " dualAlt.leftFirst=" + dualAltLeftFirst
                + " dualAlt.rightFirst=" + dualAltRightFirst + " dualAlt.leftLast=" + dualAltLeftLast
                + " dualAlt.rightLast=" + dualAltRightLast + " dualAlt.held=" + heldAltSides);
        w.println(prefix + "recent=" + sequence);
        w.println(prefix + "recentTiming=" + timingSequence);
    }

    private static void trimSequence(StringBuilder events) {
        if (events.length() > 900) events.delete(0, events.indexOf(" ", 220) + 1);
    }

    private static String pressOrder(int first) {
        return first == LEFT ? "左 → 右" : "右 → 左";
    }

    private static void showText(TextView label, String value) {
        if (!TextUtils.equals(label.getText(), value)) label.setText(value);
    }

    private Button button(String text) {
        Button button = new Button(this, null, android.R.attr.borderlessButtonStyle);
        button.setText(text);
        button.setTextSize(15);
        button.setTextColor(GREEN);
        button.setAllCaps(false);
        button.setMinimumHeight(dp(48));
        return button;
    }

    private LinearLayout column() {
        LinearLayout layout = new LinearLayout(this);
        layout.setOrientation(LinearLayout.VERTICAL);
        return layout;
    }

    private LinearLayout card(int color) {
        LinearLayout section = column();
        section.setPadding(dp(17), dp(14), dp(17), dp(14));
        section.setBackground(shape(color, 18));
        return section;
    }

    private TextView label(String text, int sp, int color, boolean bold) {
        TextView view = new TextView(this);
        view.setText(text);
        view.setTextSize(sp);
        view.setTextColor(color);
        if (bold) view.setTypeface(Typeface.DEFAULT, Typeface.BOLD);
        return view;
    }

    private int dp(int value) {
        return Math.round(value * getResources().getDisplayMetrics().density);
    }

    private GradientDrawable shape(int color, int radius) {
        GradientDrawable drawable = new GradientDrawable();
        drawable.setColor(color);
        drawable.setCornerRadius(dp(radius));
        return drawable;
    }

    private LinearLayout.LayoutParams top(int width, int height, int margin) {
        LinearLayout.LayoutParams params = new LinearLayout.LayoutParams(width, height);
        params.topMargin = dp(margin);
        return params;
    }
}
