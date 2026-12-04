package com.payment.song.capturedebug;

import android.util.Log;

/** 抓包模块统一 logcat tag。过滤：{@code adb logcat -s dy-capture dy-capture-ssl}。 */
public final class CaptureLog {

    public static final String TAG = "dy-capture";

    private CaptureLog() {}

    public static void i(String msg) { Log.i(TAG, msg); }

    public static void w(String msg) { Log.w(TAG, msg); }

    public static void w(String msg, Throwable t) { Log.w(TAG, msg, t); }
}
