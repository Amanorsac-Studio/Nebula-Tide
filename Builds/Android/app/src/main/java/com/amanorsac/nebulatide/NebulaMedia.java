package com.amanorsac.nebulatide;

import android.app.Activity;
import android.app.Notification;
import android.app.NotificationChannel;
import android.app.NotificationManager;
import android.app.PendingIntent;
import android.content.BroadcastReceiver;
import android.content.Context;
import android.content.Intent;
import android.content.IntentFilter;
import android.media.AudioManager;
import android.media.MediaMetadata;
import android.media.session.MediaSession;
import android.media.session.PlaybackState;
import android.os.Build;
import android.view.WindowManager;

/**
 * The Android side of MobileMedia.h: a media session so the lock screen and
 * earbuds can play/stop the pad, a media-style notification that carries the
 * controls, the "audio becoming noisy" signal when headphones are pulled, and
 * screen brightness for the night view. Driven from C++ over JNI.
 */
public final class NebulaMedia
{
    private static final String CHANNEL = "nebula_playback";
    private static final int NOTIFICATION_ID = 7;

    private static MediaSession session;
    private static BroadcastReceiver noisyReceiver;
    private static Activity activity;
    private static float savedBrightness = -2.0f;
    private static String lastTitle = "", lastText = "";
    private static boolean lastPlaying = false;

    // Implemented in MobileMedia_android.cpp
    public static native void onRemotePlay();
    public static native void onRemoteStop();
    public static native void onHeadphonesPulled();

    public static void init (Activity a)
    {
        if (session != null) return;
        activity = a;
        Context ctx = a.getApplicationContext();

        session = new MediaSession (ctx, "NebulaTide");
        session.setCallback (new MediaSession.Callback()
        {
            @Override public void onPlay()  { onRemotePlay(); }
            @Override public void onPause() { onRemoteStop(); }
            @Override public void onStop()  { onRemoteStop(); }
        });
        session.setActive (true);

        noisyReceiver = new BroadcastReceiver()
        {
            @Override public void onReceive (Context c, Intent i)
            {
                if (AudioManager.ACTION_AUDIO_BECOMING_NOISY.equals (i.getAction()))
                    onHeadphonesPulled();
            }
        };
        ctx.registerReceiver (noisyReceiver, new IntentFilter (AudioManager.ACTION_AUDIO_BECOMING_NOISY));

        if (Build.VERSION.SDK_INT >= 26)
        {
            NotificationManager nm = (NotificationManager) ctx.getSystemService (Context.NOTIFICATION_SERVICE);
            NotificationChannel ch = new NotificationChannel (CHANNEL, "Playback", NotificationManager.IMPORTANCE_LOW);
            ch.setShowBadge (false);
            nm.createNotificationChannel (ch);
        }
    }

    public static void shutdown()
    {
        if (session == null) return;
        Context ctx = activity.getApplicationContext();
        try { ctx.unregisterReceiver (noisyReceiver); } catch (Exception ignored) {}
        ((NotificationManager) ctx.getSystemService (Context.NOTIFICATION_SERVICE)).cancel (NOTIFICATION_ID);
        session.setActive (false);
        session.release();
        session = null;
        setScreenBrightness (-1.0f);
    }

    public static void setNowPlaying (String title, String text, boolean playing)
    {
        if (session == null) return;
        if (title.equals (lastTitle) && text.equals (lastText) && playing == lastPlaying) return;
        lastTitle = title; lastText = text; lastPlaying = playing;

        session.setMetadata (new MediaMetadata.Builder()
            .putString (MediaMetadata.METADATA_KEY_TITLE, title.isEmpty() ? "Nebula Tide" : title)
            .putString (MediaMetadata.METADATA_KEY_ARTIST, text)
            .build());

        long actions = PlaybackState.ACTION_PLAY | PlaybackState.ACTION_PAUSE
                     | PlaybackState.ACTION_STOP | PlaybackState.ACTION_PLAY_PAUSE;
        session.setPlaybackState (new PlaybackState.Builder()
            .setActions (actions)
            .setState (playing ? PlaybackState.STATE_PLAYING : PlaybackState.STATE_PAUSED, 0, 1.0f)
            .build());

        Context ctx = activity.getApplicationContext();
        NotificationManager nm = (NotificationManager) ctx.getSystemService (Context.NOTIFICATION_SERVICE);
        if (! playing)
        {
            nm.cancel (NOTIFICATION_ID);
            return;
        }

        Intent open = new Intent (ctx, activity.getClass());
        open.setFlags (Intent.FLAG_ACTIVITY_SINGLE_TOP);
        PendingIntent tap = PendingIntent.getActivity (ctx, 0, open,
            PendingIntent.FLAG_UPDATE_CURRENT | (Build.VERSION.SDK_INT >= 23 ? PendingIntent.FLAG_IMMUTABLE : 0));

        Notification.Builder b = Build.VERSION.SDK_INT >= 26 ? new Notification.Builder (ctx, CHANNEL)
                                                             : new Notification.Builder (ctx);
        b.setContentTitle (title.isEmpty() ? "Nebula Tide" : title)
         .setContentText (text)
         .setSmallIcon (ctx.getApplicationInfo().icon)
         .setContentIntent (tap)
         .setOngoing (true)
         .setVisibility (Notification.VISIBILITY_PUBLIC)
         .setStyle (new Notification.MediaStyle().setMediaSession (session.getSessionToken()));
        try { nm.notify (NOTIFICATION_ID, b.build()); } catch (Exception ignored) {}
    }

    public static void setScreenBrightness (final float level)
    {
        if (activity == null) return;
        activity.runOnUiThread (new Runnable()
        {
            @Override public void run()
            {
                WindowManager.LayoutParams lp = activity.getWindow().getAttributes();
                if (level < 0.0f)
                {
                    if (savedBrightness > -2.0f) { lp.screenBrightness = savedBrightness; savedBrightness = -2.0f; }
                }
                else
                {
                    if (savedBrightness <= -2.0f) savedBrightness = lp.screenBrightness;
                    lp.screenBrightness = Math.max (0.01f, Math.min (1.0f, level));
                }
                activity.getWindow().setAttributes (lp);
            }
        });
    }
}
